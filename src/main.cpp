#include <atomic>
#include <cstdio>

#include <QByteArray>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QDebug>
#include <QMetaObject>
#include <QtWidgets/QApplication>

#include "app/AppShell.hpp"
#include "app/SingleInstance.hpp"

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

/**
 * Garante que o app rode via XWayland quando o sistema usa Wayland.
 *
 * Wayland, por segurança, impede qualquer janela de cliente de se forçar acima
 * de outra janela fullscreen de outro cliente.  Para um overlay de jogo isso
 * é fatal — a única solução sem implementar wlr-layer-shell do zero é usar o
 * backend X11 (XWayland), que:
 *   • Suporta override_redirect (BypassWindowManagerHint) nativo.
 *   • Cobre 99 % dos jogos no Linux (Steam/Proton/Wine rodam em XWayland).
 *   • Funciona em KDE, GNOME, Sway, Hyprland — desde que XWayland esteja ativo.
 *
 * A variável precisa ser definida ANTES de qualquer QApplication ou
 * QGuiApplication ser instanciado.
 */
static void enforceXWaylandIfNeeded() {
    // Se o usuário já forçou explicitamente uma plataforma, respeitamos.
    if (!qgetenv("QT_QPA_PLATFORM").isEmpty()) {
        return;
    }

    const bool isWayland =
        qgetenv("XDG_SESSION_TYPE") == "wayland"
        || !qgetenv("WAYLAND_DISPLAY").isEmpty();

    if (!isWayland) {
        return; // Já é X11 nativo — nada a fazer.
    }

    // Verifica se um servidor X está disponível (XWayland).
    if (qgetenv("DISPLAY").isEmpty()) {
        // XWayland não está rodando: sem overlay, mas o app ainda funciona.
        return;
    }

    // Força o backend XCB (X11/XWayland) para que o overlay possa usar
    // override_redirect e ficar acima de jogos fullscreen.
    qputenv("QT_QPA_PLATFORM", "xcb");
}

#if defined(Q_OS_WIN)
namespace {

std::atomic<bool> g_shutdownComplete{false};

/**
 * Ctrl+C / fechar o console / logoff: pede um encerramento normal ao loop do Qt para
 * que os destrutores parem a sessão ETW (senão ela fica órfã até o próximo início).
 * Em CLOSE/LOGOFF/SHUTDOWN o Windows mata o processo quando o handler retorna, então
 * esperamos (até 5 s) o main() terminar a limpeza.
 */
BOOL WINAPI consoleCtrlHandler(DWORD type) {
    if (QCoreApplication* app = QCoreApplication::instance()) {
        QMetaObject::invokeMethod(app, []() { QCoreApplication::quit(); }, Qt::QueuedConnection);
    }
    if (type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT) {
        for (int i = 0; i < 50 && !g_shutdownComplete.load(); ++i) {
            Sleep(100);
        }
    }
    return TRUE;
}

/// Em segundo plano não deixa uma janela de console aberta (build de console/Debug).
void detachOwnConsole() {
    DWORD processes[2]{};
    const HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    const bool stderrIsConsole = err != nullptr && err != INVALID_HANDLE_VALUE && GetFileType(err) == FILE_TYPE_CHAR;
    // Só quando o console foi criado só para nós (não veio de um terminal) e a saída não foi
    // redirecionada para arquivo (nesse caso os logs continuam no arquivo).
    if (stderrIsConsole && GetConsoleWindow() != nullptr && GetConsoleProcessList(processes, 2) == 1) {
        FreeConsole();
    }
}

} // namespace
#endif

int main(int argc, char* argv[]) {
    enforceXWaylandIfNeeded();
    // resources.qrc (tema e ícones FM+) é compilado na biblioteca estática ny_ui: sem
    // isso o linker descarta o registro e :/icons/... e :/styles/... ficam vazios.
    Q_INIT_RESOURCE(resources);

    QApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral("0.2.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("NyFusion Monitor"));
    parser.addHelpOption();
    const QCommandLineOption backgroundOption(
        QStringList{QStringLiteral("b"), QStringLiteral("background")},
        QStringLiteral("Inicia em segundo plano (só ícone na bandeja), com a captura ativa."));
    const QCommandLineOption headlessOption(
        QStringLiteral("headless"),
        QStringLiteral("Inicia sem janela e sem bandeja (coletor puro). Encerre com --quit."));
    const QCommandLineOption quitOption(
        QStringLiteral("quit"),
        QStringLiteral("Pede para a instância em execução encerrar e sai."));
    const QCommandLineOption pairOption(
        QStringLiteral("pair"),
        QStringLiteral("Abre o pareamento do app mobile na instância em execução e mostra PIN, endereços e QR."));
    const QCommandLineOption noMobileOption(
        QStringLiteral("no-mobile"),
        QStringLiteral("Não inicia o servidor LAN do app mobile nesta sessão."));
    const QCommandLineOption mobilePortOption(
        QStringLiteral("mobile-port"),
        QStringLiteral("Porta TCP do servidor mobile (padrão: 47800, tenta até 47809)."),
        QStringLiteral("porta"));
    const QCommandLineOption mobileBindOption(
        QStringLiteral("mobile-bind"),
        QStringLiteral("Endereço local para o servidor mobile (padrão: todas as interfaces; ex.: 127.0.0.1 para testes)."),
        QStringLiteral("endereço"));
    parser.addOption(backgroundOption);
    parser.addOption(headlessOption);
    parser.addOption(quitOption);
    parser.addOption(pairOption);
    parser.addOption(noMobileOption);
    parser.addOption(mobilePortOption);
    parser.addOption(mobileBindOption);
    parser.process(app);

    ny::ui::app::LaunchOptions options;
    options.background = parser.isSet(backgroundOption);
    options.headless = parser.isSet(headlessOption);
    options.mobile.disabledByCli = parser.isSet(noMobileOption);
    options.mobile.bindAddress = parser.value(mobileBindOption).trimmed();
    if (parser.isSet(mobilePortOption)) {
        bool ok = false;
        const uint port = parser.value(mobilePortOption).toUInt(&ok);
        if (!ok || port < 1024 || port > 65535) {
            qWarning().noquote() << "[App] --mobile-port inválida (use 1024–65535)";
            return 2;
        }
        options.mobile.port = static_cast<quint16>(port);
    }

    // ── Instância única: uma só sessão ETW/coleta por usuário ────────────────
    if (parser.isSet(quitOption)) {
        const bool delivered = ny::ui::app::SingleInstance::sendToPrimary(QStringLiteral("quit"));
        qInfo().noquote() << (delivered ? "[App] instância em execução encerrando"
                                        : "[App] nenhuma instância em execução");
        return 0;
    }

    if (parser.isSet(pairOption)) {
        QString reply;
        const bool delivered = ny::ui::app::SingleInstance::sendToPrimary(QStringLiteral("pair"), 5000, &reply);
        if (!delivered) {
            qInfo().noquote() << "[App] nenhuma instância em execução; inicie o app (ex.: --background) e repita --pair";
            return 1;
        }
#if defined(Q_OS_WIN)
        SetConsoleOutputCP(CP_UTF8);   // QR usa caracteres de bloco Unicode
#endif
        const QByteArray out = reply.toUtf8() + '\n';
        fwrite(out.constData(), 1, static_cast<size_t>(out.size()), stdout);
        fflush(stdout);
        return 0;
    }

    ny::ui::app::SingleInstance instance;
    if (!instance.tryBecomePrimary()) {
        const bool hidden = options.background || options.headless;
        const QString command = hidden ? QStringLiteral("background") : QStringLiteral("show");
#if defined(Q_OS_WIN)
        if (!hidden) {
            AllowSetForegroundWindow(ASFW_ANY);   // deixa a instância principal vir para frente
        }
#endif
        const bool delivered = ny::ui::app::SingleInstance::sendToPrimary(command);
        qInfo().noquote() << "[App] já existe uma instância em execução; comando" << command
                          << (delivered ? "entregue" : "não confirmado");
        return 0;
    }

#if defined(Q_OS_LINUX)
    // ── Imprime instrução do hook LD_PRELOAD (somente Linux) ──────────────────
    const QString hookPath = QDir(QCoreApplication::applicationDirPath())
                                .filePath(QStringLiteral("libny_fps_hook.so"));
    qInfo().noquote()
        << "\n╔══════════════════════════════════════════════════════════════╗"
        << "\n║  NyFusion Monitor — para FPS real adicione ao Steam:         ║"
        << "\n║  Opções de lançamento do jogo:                                ║"
        << "\n║  LD_PRELOAD=" + hookPath + " %command%"
        << "\n╚══════════════════════════════════════════════════════════════╝\n";
#endif

#if defined(Q_OS_WIN)
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
    if (options.background || options.headless) {
        detachOwnConsole();
    }
#endif

    int exitCode = 0;
    {
        ny::ui::app::AppShell shell(options);
        instance.setCommandHandler([&shell](const QString& command) { return shell.handleCommand(command); });
        exitCode = app.exec();
    }   // ~AppShell: janela → bandeja → runtime (FrameMetricsService para a sessão ETW)
    qInfo().noquote() << "[App] encerrado";

#if defined(Q_OS_WIN)
    g_shutdownComplete.store(true);
#endif
    return exitCode;
}