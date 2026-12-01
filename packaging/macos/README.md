# Instalador macOS (Intel) — NyFusion Monitor

Gera um disco `.dmg` com `NyFusion Monitor.app` para macOS 12+ em **Intel (x86_64)**.
Não há build Apple Silicon neste pacote.

## Um comando

Na raiz do repositório, com o Qt 6 oficial já instalado:

```bash
bash packaging/macos/build-dmg.sh
```

O `.dmg` fica em `out/installer/NyFusionMonitor-<versão>-alpha-macos-intel.dmg`
(pasta ignorada pelo git; não commitar binários). A versão é lida de
`project(... VERSION ...)` e `NY_VERSION_PRERELEASE` no `CMakeLists.txt` da raiz
(hoje **0.12.0 Alpha**).

Pré-requisitos para *gerar* o pacote (não são necessários na máquina de destino):

- Xcode Command Line Tools (`clang++`, `sips`, `iconutil`, `hdiutil`, `codesign`)
- Qt 6 em `~/Qt/6.x/macos` (ou `CMAKE_PREFIX_PATH` / `Qt6_DIR`)
- CMake (o do CLion ou o do Homebrew)

O script configura um build Release em `cmake-build-release` (preset `macos-release`)
e empacota com `macdeployqt`. A assinatura é **ad hoc** (`codesign --sign -`):
o Gatekeeper pode pedir “Abrir mesmo assim” na primeira execução em outra máquina.
Não usamos certificado de desenvolvedor Apple neste Alpha.

## O que vai no pacote

- `NyFusion Monitor.app` (Release, Intel x86_64), com frameworks e plugins Qt
- Ícone `.icns` gerado a partir dos PNGs do repositório
- `Info.plist` com versão **0.12.0 Alpha** (`CFBundleShortVersionString` 0.12.0)
- Licença GPL-3 (`LICENSE`) e `THIRD_PARTY.md`
- `uninstall.sh` e o modelo opcional de LaunchAgent

Não vai no pacote: kexts, drivers, nem desabilitação de SIP. O app roda em userspace.

## Instalação

1. Abra o `.dmg`.
2. Arraste **NyFusion Monitor** para a pasta **Aplicativos**.
3. Abra o app em Aplicativos (se o Gatekeeper avisar, use “Abrir mesmo assim”
   em Ajustes do Sistema → Privacidade e segurança).

O servidor do app mobile escuta em `0.0.0.0:47800` (até 47809). Este script
**não altera o firewall** nem as preferências de rede. Se o celular não
conectar, autorize o app no firewall do macOS você mesmo.

## Início no login (opcional)

No macOS 13+ (incluindo o Tahoe), use a opção **Iniciar ao entrar no login** no
menu da barra de menus do app. Isso registra um Login Item via `SMAppService`
(integra-se a Ajustes do Sistema > Geral > Itens de Login). Na primeira vez o
sistema pode pedir confirmação.

No macOS 12, ou se o app estiver a correr fora de um `.app` (build de desenvolvimento),
o mesmo item cai num LaunchAgent do utilizador (`~/Library/LaunchAgents/com.nyfari.NyFusionMonitor.plist`),
sem sudo.

Para remover pela linha de comando:

```bash
"/Applications/NyFusion Monitor.app/Contents/MacOS/NyFusionMonitor" --unregister-login-item
```

O `uninstall.sh` chama essa opção antes de apagar o `.app`.

## Desinstalação

```bash
bash "/Applications/NyFusion Monitor.app/Contents/Resources/uninstall.sh"
# ou, depois de montar o .dmg:
bash /Volumes/NyFusion\ Monitor/uninstall.sh
```

Isso encerra o app (`--quit`), remove o item de login (`SMAppService` ou LaunchAgent),
e apaga `/Applications/NyFusion Monitor.app`. Logs (`~/Library/Logs/Nyfari/NyFusionMonitor`) e
preferências (`~/Library/Preferences/com.Nyfari.NyFusionMonitor.plist`) só são
apagados com `--remove-data`.

## Limitações conhecidas neste Alpha (Hackintosh Intel / Tahoe)

- **Frequência da CPU**: `hw.cpufrequency` é só o nominal. A frequência
  exibida é uma estimativa por laço curto de instruções (rotulada na origem),
  no máximo a cada 5 s e só com a janela visível ou um cliente mobile ativo,
  limitada aos rácios XCPM (neste Xeon, 800–3100 MHz). Não é o rácio instantâneo
  do kernel (isso exigiria IOReport privilegiado / MSR).
- **Temperatura e consumo da CPU**: lidos do AppleSMC/VirtualSMC em userspace
  (struct SMC de 80 bytes, seletores READ_KEYINFO=9 e READ_BYTES=5). Requer o
  plugin `SMCProcessor.kext` (já presente neste sistema).
- **Fãs da CPU/chassis**: chaves `F*Ac` do SMC e, em fallback, `SMCSuperIO`.
- **GPU AMD**: uso, relógio, temperatura, potência, fã e VRAM via
  `IOAccelerator` / `PerformanceStatistics`. **APPLY** (clock/tensão/power
  limit) não existe em API pública no macOS; a UI explica isso. Ajuste
  permanente no Hackintosh seria via `device-properties` no OpenCore
  (`PP_PhmSoftPowerPlayTable`), com backup da EFI — o app não altera a EFI.
- **FPS**: ScreenCaptureKit conta quadros da janela em primeiro plano (jogos/
  apps 3D, com lista de bloqueio). A permissão de Gravação da Tela só é pedida quando há um jogo/alvo elegível.
  Limitado ao refresh do compositor; não injeta código e não identifica D3D/VK.
- **mDNS**: anunciado via Bonjour (`_nyfusion._tcp`). Alternativa: QR ou IP.

## Licença

O app e este pacote são **GNU GPL-3.0**. A cópia da licença vai no `.dmg` e
dentro do `.app` (`Contents/Resources/LICENSE`).
