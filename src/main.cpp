#include <atomic>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>

#include <QByteArray>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QDebug>
#include <QMetaObject>
#include <QThread>
#include <QStandardPaths>
#include <QtWidgets/QApplication>

#include "app/AppShell.hpp"
#include "app/SingleInstance.hpp"
#if defined(Q_OS_MACOS)
#include "app/mac/MacLoginItem.hpp"
#endif
#include "ny_version.hpp"
#if defined(Q_OS_WIN)
#include "windows/lowlevel/PawnIoBackend.hpp"
#include <fstream>
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
#include "ny/log/Logger.hpp"
#endif
#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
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
std::atomic<bool> g_mirrorLogsToConsole{false};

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

/// Em segundo plano não deixa uma janela de console aberta (ex.: --console).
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

bool argvHasFlag(int argc, char* argv[], const char* name) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0) {
            return true;
        }
    }
    return false;
}

bool argvHasAnyFlag(int argc, char* argv[], const char* const* names, int count) {
    for (int i = 0; i < count; ++i) {
        if (argvHasFlag(argc, argv, names[i])) {
            return true;
        }
    }
    return false;
}

void qtMessageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg) {
    ny::log::Level level = ny::log::Level::Info;
    switch (type) {
    case QtDebugMsg:    level = ny::log::Level::Debug; break;
    case QtInfoMsg:     level = ny::log::Level::Info;  break;
    case QtWarningMsg:  level = ny::log::Level::Warn;  break;
    case QtCriticalMsg:
    case QtFatalMsg:    level = ny::log::Level::Error; break;
    }
    const char* tag = (ctx.category && ctx.category[0] != '\0') ? ctx.category : "Qt";
    const QString text = qFormatLogMessage(type, ctx, msg);
    ny::log::Logger::log(level, tag, text.toStdString());
    if (g_mirrorLogsToConsole.load()) {
        const QByteArray line = text.toUtf8();
        fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stderr);
        fputc('\n', stderr);
        fflush(stderr);
    }
}

void ensureWindowsConsole(bool allocateIfNeeded) {
    if (GetConsoleWindow() == nullptr) {
        const bool attached = AttachConsole(ATTACH_PARENT_PROCESS) != 0;
        if (!attached) {
            if (!allocateIfNeeded || !AllocConsole()) {
                return;
            }
            SetConsoleTitleW(L"NyFusion Monitor");
        }
    }
    FILE* fp = nullptr;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
    freopen_s(&fp, "CONIN$", "r", stdin);
    std::cout.clear();
    std::cerr.clear();
    std::cin.clear();
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    g_mirrorLogsToConsole.store(true);
}

void redirectStdioToLogger() {
    HANDLE readHandle = INVALID_HANDLE_VALUE;
    HANDLE writeHandle = INVALID_HANDLE_VALUE;
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = FALSE;
    if (!CreatePipe(&readHandle, &writeHandle, &sa, 0)) {
        return;
    }
    SetStdHandle(STD_OUTPUT_HANDLE, writeHandle);
    SetStdHandle(STD_ERROR_HANDLE, writeHandle);
    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(writeHandle), _O_TEXT);
    if (fd == -1) {
        CloseHandle(writeHandle);
        CloseHandle(readHandle);
        return;
    }
    _dup2(fd, _fileno(stdout));
    _dup2(fd, _fileno(stderr));
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    std::cout.clear();
    std::cerr.clear();
    std::thread([readHandle]() {
        char buf[1024];
        DWORD n = 0;
        std::string acc;
        while (ReadFile(readHandle, buf, sizeof(buf), &n, nullptr) && n > 0) {
            acc.append(buf, buf + n);
            std::size_t pos = 0;
            while ((pos = acc.find('\n')) != std::string::npos) {
                std::string line = acc.substr(0, pos);
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (!line.empty()) {
                    ny::log::Logger::log(ny::log::Level::Debug, "stdio", line);
                }
                acc.erase(0, pos + 1);
            }
        }
        if (!acc.empty()) {
            ny::log::Logger::log(ny::log::Level::Debug, "stdio", acc);
        }
        CloseHandle(readHandle);
    }).detach();
}

void initFileLogging(int argc, char* argv[]) {
    QCoreApplication::setOrganizationName(QStringLiteral("Nyfari"));
    QCoreApplication::setApplicationName(QStringLiteral("NyFusionMonitor"));
    const QString logDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                           + QStringLiteral("/logs");
    const QString logPath = QDir(logDir).filePath(QStringLiteral("ny-fusion-monitor.log"));
    ny::log::Logger::init(logPath.toStdString());
    qInstallMessageHandler(qtMessageHandler);

    static const char* kConsoleFlag[] = {"--console"};
    static const char* kCliFlags[] = {
        "--console", "-h", "--help", "-v", "--version", "--pair", "--quit", "--probe-pawnio"};
    const bool wantConsole = argvHasAnyFlag(argc, argv, kConsoleFlag, 1);
    const bool wantCliStdio = argvHasAnyFlag(argc, argv, kCliFlags, 8);
    if (wantCliStdio) {
        ensureWindowsConsole(wantConsole);
    } else {
        redirectStdioToLogger();
    }
    ny::log::Logger::log(
        ny::log::Level::Info,
        "App",
        std::string("iniciando, log em ") + logPath.toStdString());
}

} // namespace
#endif


#if defined(Q_OS_MACOS)
namespace {
void qtMessageHandlerMac(QtMsgType type, const QMessageLogContext& ctx, const QString& msg) {
    ny::log::Level level = ny::log::Level::Info;
    switch (type) {
    case QtDebugMsg:    level = ny::log::Level::Debug; break;
    case QtInfoMsg:     level = ny::log::Level::Info;  break;
    case QtWarningMsg:  level = ny::log::Level::Warn;  break;
    case QtCriticalMsg:
    case QtFatalMsg:    level = ny::log::Level::Error; break;
    }
    const char* tag = (ctx.category && ctx.category[0] != '\0') ? ctx.category : "Qt";
    ny::log::Logger::log(level, tag, qFormatLogMessage(type, ctx, msg).toStdString());
}

void initFileLoggingMac() {
    QCoreApplication::setOrganizationName(QStringLiteral("Nyfari"));
    QCoreApplication::setApplicationName(QStringLiteral("NyFusionMonitor"));
    // Equivalente ao AppLocalData do Windows: Application Support; cópia em Logs é o hábito do macOS.
    const QString logDir = QDir::homePath() + QStringLiteral("/Library/Logs/Nyfari/NyFusionMonitor");
    QDir().mkpath(logDir);
    const QString logPath = QDir(logDir).filePath(QStringLiteral("ny-fusion-monitor.log"));
    ny::log::Logger::init(logPath.toStdString());
    qInstallMessageHandler(qtMessageHandlerMac);
    ny::log::Logger::log(ny::log::Level::Info, "App",
        std::string("iniciando, log em ") + logPath.toStdString());
}
} // namespace
#endif

int main(int argc, char* argv[]) {
    enforceXWaylandIfNeeded();
    // resources.qrc (tema e ícones FM+) é compilado na biblioteca estática ny_ui: sem
    // isso o linker descarta o registro e :/icons/... e :/styles/... ficam vazios.
    Q_INIT_RESOURCE(resources);

#if defined(Q_OS_WIN)
    initFileLogging(argc, argv);
#elif defined(Q_OS_MACOS)
    initFileLoggingMac();
#endif

    QApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral(NY_VERSION_DISPLAY));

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
#if defined(Q_OS_WIN)
    const QCommandLineOption consoleOption(
        QStringLiteral("console"),
        QStringLiteral("Abre uma janela de console e também escreve os logs nela."));
    const QCommandLineOption probePawnIoOption(
        QStringLiteral("probe-pawnio"),
        QStringLiteral("Diagnostica o PawnIO/IntelMSR (abre o device, carrega o módulo, lê MSR) e sai. Rode como administrador."));
#endif
    parser.addOption(backgroundOption);
    parser.addOption(headlessOption);
    const QCommandLineOption unregisterLoginOption(
        QStringLiteral("unregister-login-item"),
        QStringLiteral("Remove o item de login (SMAppService / LaunchAgent) e sai."));
    parser.addOption(quitOption);
    parser.addOption(unregisterLoginOption);
    parser.addOption(pairOption);
    parser.addOption(noMobileOption);
    parser.addOption(mobilePortOption);
    parser.addOption(mobileBindOption);
#if defined(Q_OS_WIN)
    parser.addOption(consoleOption);
    parser.addOption(probePawnIoOption);
#endif
    parser.process(app);

#if defined(Q_OS_MACOS)
    if (parser.isSet(unregisterLoginOption)) {
        QString error;
        const bool ok = ny::ui::app::mac::MacLoginItem::setEnabled(false, &error);
        if (!ok) {
            qWarning().noquote() << "[App] falha ao remover o item de login:" << error;
            return 1;
        }
        qInfo().noquote() << "[App] item de login removido.";
        return 0;
    }
#endif


#if defined(Q_OS_WIN)
    if (parser.isSet(probePawnIoOption)) {
        AllocConsole();
        FILE* fp = nullptr;
        freopen_s(&fp, "CONOUT$", "w", stdout);
        freopen_s(&fp, "CONOUT$", "w", stderr);
        SetConsoleOutputCP(CP_UTF8);

        ny::infra::windows::lowlevel::PawnIoBackend backend;
        const std::string report = backend.diagnose();

        const QString outPath = QDir::temp().filePath(QStringLiteral("ny-fusion-pawnio-probe.txt"));
        std::ofstream file(outPath.toStdWString());
        if (file) {
            file << report;
            if (!report.empty() && report.back() != '\n') {
                file << '\n';
            }
        }
        std::fputs(report.c_str(), stdout);
        if (!report.empty() && report.back() != '\n') {
            std::fputc('\n', stdout);
        }
        std::fprintf(stdout, "\nRelatório também em: %s\n", qUtf8Printable(outPath));
        std::fflush(stdout);
        ny::log::Logger::shutdown();
        return 0;
    }
#endif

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
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        ny::log::Logger::shutdown();
#endif
        return 0;
    }

    if (parser.isSet(pairOption)) {
        QString reply;
        const bool delivered = ny::ui::app::SingleInstance::sendToPrimary(QStringLiteral("pair"), 5000, &reply);
        if (!delivered) {
            qInfo().noquote() << "[App] nenhuma instância em execução; inicie o app (ex.: --background) e repita --pair";
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
            ny::log::Logger::shutdown();
#endif
            return 1;
        }
#if defined(Q_OS_WIN)
        SetConsoleOutputCP(CP_UTF8);   // QR usa caracteres de bloco Unicode
#endif
        const QByteArray out = reply.toUtf8() + '\n';
        fwrite(out.constData(), 1, static_cast<size_t>(out.size()), stdout);
        fflush(stdout);
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        ny::log::Logger::shutdown();
#endif
        return 0;
    }

    ny::ui::app::SingleInstance instance;
#if defined(Q_OS_WIN)
    // Se uma instância média já está no ar e esta é elevada, pede para ela sair
    // e assume o lugar — senão "Executar como administrador" só chama show na
    // instância antiga e a temperatura do PawnIO nunca aparece.
    auto takeOverIfElevated = [](ny::ui::app::SingleInstance& inst) -> bool {
        if (inst.tryBecomePrimary()) {
            return true;
        }
        if (!ny::ui::app::SingleInstance::isProcessElevated()) {
            return false;
        }
        QString status;
        const bool gotStatus = ny::ui::app::SingleInstance::sendToPrimary(
            QStringLiteral("status"), 3000, &status);
        const bool primaryElevated = gotStatus && status.contains(QStringLiteral("elevated=1"));
        if (primaryElevated) {
            return false;
        }
        qInfo().noquote() << "[App] instância sem elevação em execução; encerrando-a para assumir como administrador";
        const bool quitDelivered = ny::ui::app::SingleInstance::sendToPrimary(QStringLiteral("quit"), 8000);
        if (!quitDelivered) {
            qWarning().noquote() << "[App] não foi possível pedir o encerramento da instância anterior";
        }
        for (int i = 0; i < 50; ++i) {
            QThread::msleep(100);
            if (inst.tryBecomePrimary()) {
                return true;
            }
        }
        return false;
    };
    bool becamePrimary = takeOverIfElevated(instance);
    if (!becamePrimary && !ny::ui::app::SingleInstance::isProcessElevated()
        && !options.headless) {
        // Nada no ar: tenta a tarefa agendada (Highest) e mostra a janela via IPC.
        // A atalho do Menu Iniciar continua apontando para o exe (sem UAC).
        QString dummy;
        const bool alreadyUp = ny::ui::app::SingleInstance::sendToPrimary(
            QStringLiteral("status"), 400, &dummy);
        if (!alreadyUp && ny::ui::app::SingleInstance::startLogonScheduledTask()) {
            const QString command = (options.background)
                ? QStringLiteral("background")
                : QStringLiteral("show");
            if (!options.background) {
                AllowSetForegroundWindow(ASFW_ANY);
            }
            const bool delivered = ny::ui::app::SingleInstance::sendToPrimary(command, 15000);
            qInfo().noquote() << "[App] iniciado via tarefa agendada; comando" << command
                              << (delivered ? "entregue" : "não confirmado");
            ny::log::Logger::shutdown();
            return 0;
        }
    }
    if (!becamePrimary) {
#else
    if (!instance.tryBecomePrimary()) {
#endif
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
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        ny::log::Logger::shutdown();
#endif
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
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    ny::log::Logger::shutdown();
#endif
    return exitCode;
}
