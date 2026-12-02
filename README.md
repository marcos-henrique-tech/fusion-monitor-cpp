# NyFusion Monitor

[![CI](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/actions/workflows/ci.yml) [![CodeQL](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/actions/workflows/codeql.yml/badge.svg?branch=main)](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/actions/workflows/codeql.yml) [![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE) [![Status: Alpha](https://img.shields.io/badge/status-alpha-orange)](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/releases)

**Monitore seu hardware e o desempenho de jogos em tempo real, no PC e no celular.**

[Downloads Alpha](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/releases) · [App Android](https://github.com/marcos-henrique-tech/FusionMonitorApp) · [Reportar problema](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/issues/new/choose) · [Contribuir](CONTRIBUTING.md) · [Segurança](SECURITY.md)

> **Pré-lançamento para testes:** Windows x64 e macOS Intel. Os instaladores não têm assinatura de produção; não há pacote Linux ou Apple Silicon neste lançamento. A revisão de distribuição está em andamento ([status](docs/release-compliance.md)). Para avaliar o projeto, prefira o código-fonte e os builds de desenvolvimento enquanto a revisão estiver aberta.

NyFusion Monitor é um sistema de monitoramento de hardware moderno, modular e
multiplataforma, desenvolvido em **C++20** com **Qt 6**, inspirado em
ferramentas como **HWMonitor** e **MSI Afterburner**. Foi projetado desde o
início para oferecer uma **base única de monitoramento independente do
sistema operacional**.

Versão atual: **v0.12.0 Alpha** (pré-lançamento; não é uma versão estável).

**Plataformas suportadas neste pacote:**

- **Windows 10 ou 11**, 64 bits
- **macOS 12 ou posterior**, Intel (`x86_64`)

Não há build para Apple Silicon neste pacote. O domínio não conhece o sistema
operacional: código específico de cada plataforma vive apenas na
infraestrutura, com providers intercambiáveis.

## 🎯 Objetivo do Projeto

O objetivo do NyFusion Monitor é fornecer uma base sólida para:

- Monitoramento de CPU, GPU, memória, sensores e FPS em jogos
- Interface gráfica em Qt 6, com o app em janela, na bandeja ou em segundo plano
- Acompanhamento das mesmas métricas no celular, pela rede local
- Separação clara entre regras de negócio e detalhes de sistema operacional
- Evolução por plataforma sem acoplar o domínio

## 🧠 Princípios Arquiteturais

O projeto segue:

- Clean Architecture
- DDD (Domain-Driven Design)
- SOLID
- Inversão de Dependência
- Single Responsibility
- C++ moderno (C++20)

### Regras fundamentais

- O domínio não conhece o sistema operacional
- Código específico de sistema operacional vive apenas na infraestrutura
- Providers são intercambiáveis (Strategy + Factory)
- Nenhuma dependência direta entre core e infrastructure

## ✨ Funcionalidades

### Comum às plataformas suportadas

- Monitoramento de CPU, GPU, memória e sensores, com intervalo de amostragem
  configurável (0,5 / 0,75 / 1 / 1,5 / 2 s)
- Instância única, modo em segundo plano e bandeja; o **X** esconde a janela
  em vez de encerrar o app
- Versão unificada na UI e nos instaladores: **v0.12.0 Alpha**

### Windows

- Telemetria de CPU (temperatura, consumo e fans) via backends como
  PawnIO/IntelMSR, ThermGuard e LibreHardwareMonitor (WMI), com fallback
  ACPI/PDH e estado “sem sensor” quando não há temperatura
- GPU AMD via **ADL** (`atiadlxx.dll` do driver). **ADLX permanece desligado**
  (`NY_ENABLE_ADLX=OFF`)
- FPS, frametime e API via Intel PresentMon (ETW no próprio processo), só em
  jogos e apps 3D — não mede navegador, player de vídeo, DWM nem
  renderizadores em segundo plano
- Instalador Inno Setup, com opção de instalar o driver oficial **PawnIO**
  (somente na instalação para todos os usuários) e tarefa agendada elevada
  para iniciar com o Windows

### macOS

- Métricas de CPU Intel em userspace (uso, temperatura e consumo via
  AppleSMC/VirtualSMC, fãs SMC/Super I/O). A frequência efetiva é uma
  estimativa, não o rácio instantâneo do kernel
- GPU AMD via `IOAccelerator` (uso, relógio, temperatura, potência, fã e
  VRAM). Não há APPLY (clock/tensão/power limit) em API pública no macOS
- FPS da janela em primeiro plano via ScreenCaptureKit (a permissão de
  Gravação da Tela só é pedida quando há um alvo elegível). A detecção evita
  tratar IDE e utilitário como jogo
- Item de início no login (`SMAppService` no macOS 13+; LaunchAgent no
  macOS 12), tema Sistema/Escuro/Claro e anúncio Bonjour

## 📱 App mobile e protocolo

O desktop publica as métricas na LAN para um app mobile (construído à parte;
não entra nestes instaladores):

- Transporte WebSocket (JSON em texto) em `ws://<host>:<porta>/nyfm`
- Porta padrão **47800** (o desktop tenta 47800–47809 se estiver ocupada)
- Protocolo **nyfm.v1** (protocolo 1 / schema 1)
- Pareamento pela tela **Conectar celular**: PIN de 6 dígitos ou QR (código
  de uso único); nas reconexões, token de dispositivo (o desktop guarda
  apenas o SHA-256)
- Descoberta por mDNS/DNS-SD (`_nyfusion._tcp.local`), QR ou IP manual
  (no macOS o anúncio é via Bonjour)
- Keepalive: o servidor envia `{type:ping}` JSON a cada 15 s (sem frame de
  ping RFC 6455 / opcode 0x9). O timeout de ociosidade de 45 s conta **só**
  o tráfego de entrada do cliente

A especificação completa está em [`docs/mobile-protocol.md`](docs/mobile-protocol.md).

## ⚡ Desempenho no Windows

Na v0.12.0 Alpha, o uso de CPU (percentual de um núcleo) caiu com uma
enumeração de processos mais barata e menos repaints na UI. Medição em
Release, na mesma máquina, 2 rodadas de 45 s:

| Cenário | Antes | Depois | Redução |
|---|---|---|---|
| Janela aberta | 5,52% | 1,83% | −67% |
| Oculto (`--background`) | 4,73% | 0,72% | −85% |
| `--headless` | 5,21% | 1,01% | −81% |

A precisão da detecção de jogos e o visual foram preservados (0 divergências
na verificação lado a lado com a detecção anterior).

## 🚀 Instalação

Os instaladores desta Alpha estão na
[página de releases do GitHub](https://github.com/marcos-henrique-tech/fusion-monitor-cpp/releases).
Confira o SHA-256 do arquivo antes de executar.

### Windows (x64)

- Arquivo: `NyFusionMonitor-0.12.0-alpha-win64-setup.exe`
- Tamanho: 26.304.130 bytes (25,1 MiB)
- SHA-256: `4C83AC09366A3239647AFEA26D7B59B99EB09B728CC68A3010F86F146630EA54`

O instalador **não está assinado**. O SmartScreen pode exibir “O Windows
protegeu o seu PC”; em “Mais informações”, escolha executar mesmo assim se
você confiar no arquivo (confira o SHA-256).

1. Verifique o SHA-256 do `.exe`.
2. Execute o instalador.
3. Escolha instalação para todos os usuários (administrador) ou só para o
   usuário atual.
4. Na instalação para todos os usuários, você pode marcar a instalação do
   PawnIO (temperatura/fans da CPU) e “Iniciar com o Windows”. A instalação
   só para o usuário atual não instala o PawnIO e não altera o firewall.

Para remover: use “Aplicativos e recursos”. O desinstalador apaga arquivos,
atalhos, a entrada de inicialização e a tarefa `\Nyfari\NyFusion Monitor`.
**Não remove o PawnIO.** Ele pergunta se também apaga configurações e logs
(o padrão é não apagar).

Detalhes do pacote, da tarefa agendada e do firewall:
[`packaging/windows/README.md`](packaging/windows/README.md).

### macOS (Intel)

- Arquivo: `NyFusionMonitor-0.12.0-alpha-macos-intel.dmg`
- Tamanho: 25.670.415 bytes (24,5 MiB)
- SHA-256: `c6c221983484eb7b424a1ec73c14d799fa96a7f7807cfe6b3a45ee0ebd2d8d15`

O `.dmg` tem assinatura **ad hoc** e **não é notarizado**. Na primeira
abertura, o Gatekeeper pode bloquear: em Ajustes do Sistema → Privacidade e
segurança, use “Abrir mesmo assim”.

1. Abra o `.dmg` e arraste **NyFusion Monitor** para **Aplicativos**.
2. Abra o app em Aplicativos. Se o Gatekeeper avisar, use “Abrir mesmo assim”.
3. O servidor mobile escuta em `0.0.0.0:47800` (até 47809). O instalador
   **não altera o firewall**; autorize o app você mesmo se o celular não
   conectar.
4. (Opcional) “Iniciar ao entrar no login” no menu da barra de menus.

Para remover:

```bash
bash "/Applications/NyFusion Monitor.app/Contents/Resources/uninstall.sh"
```

Isso encerra o app, remove o item de login e apaga
`/Applications/NyFusion Monitor.app`. Logs e preferências só são apagados
com `--remove-data`.

Detalhes do pacote e do login item:
[`packaging/macos/README.md`](packaging/macos/README.md).

## 🛠️ Compilar a partir do código

Requisitos comuns: **CMake 3.22+**, **C++20** e **Qt 6.12.1**.

### Windows

Pré-requisitos: Visual Studio 2022 com MSVC x64 e Ninja, Qt em
`C:\Qt\6.12.1\msvc2022_64` e, para gerar o instalador, Inno Setup 6
(`winget install --id JRSoftware.InnoSetup --scope user`).

Na raiz do repositório:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build-installer.ps1
```

O script configura um build Release dedicado em `out/build/x64-release-dist`
(`CMAKE_BUILD_TYPE=Release`, gerador Ninja, prefixo do Qt informado acima) e
gera o `.exe` em `out/installer/`. Ele **não** usa um preset de usuário
`x64-release` (que pode estar como RelWithDebInfo). O prefixo do Qt pode ser
passado com `-QtPrefix`.

Os presets versionados em `CMakePresets.json` são os de macOS (`macos-debug`
e `macos-release`).

### macOS

Pré-requisitos: Xcode Command Line Tools, Qt 6 em `~/Qt/6.x/macos` (ou
`CMAKE_PREFIX_PATH` / `Qt6_DIR`) e CMake.

Para um build de desenvolvimento, use os presets do repositório:

```bash
cmake --preset macos-release
cmake --build --preset macos-release
```

Para gerar o instalador `.dmg` (o script já configura o preset
`macos-release` e empacota com `macdeployqt`):

```bash
bash packaging/macos/build-dmg.sh
```

A saída fica em `out/installer/` (pasta ignorada pelo git; não commitar
binários). A assinatura do `.app` neste Alpha é ad hoc (`codesign --sign -`).

## ⚠️ Limitações conhecidas

- Esta é uma **Alpha**. Os instaladores não têm assinatura de código
  (Windows) nem notarização (macOS); SmartScreen e Gatekeeper podem avisar
  na primeira execução.
- **ADLX** está desligado; no Windows, o backend padrão de GPU AMD é ADL.
- Ainda **não testado com um jogo Steam** real (Windows e macOS).
- Não há pacote para **Apple Silicon**.
- A instalação para todos os usuários no Windows (PawnIO silencioso, tarefa
  agendada, autostart elevado) e o diagnóstico `--probe-pawnio` como
  administrador ainda não foram validados de ponta a ponta.
- No Windows, FPS e frametime exigem administrador ou o grupo “Usuários de
  log de desempenho”; sem isso, os valores ficam vazios.
- No macOS, a frequência da CPU é estimada; o APPLY da GPU não está
  disponível; temperatura e consumo dependem do AppleSMC/VirtualSMC (e, no
  hardware de desenvolvimento, do `SMCProcessor.kext`).
- O app Android é construído à parte e não entra nestes instaladores.

## 🧭 Status do Projeto

✔ Arquitetura definida  
✔ Convenções estabilizadas  
✔ Organização por sistema operacional estabelecida  
✔ Interface gráfica em Qt 6  
✔ Pacote Windows 10/11 x64 (v0.12.0 Alpha)  
✔ Pacote macOS 12+ Intel (v0.12.0 Alpha)  
✔ Servidor do app mobile (protocolo nyfm v1)

🚧 Pré-lançamento Alpha (instaladores sem assinatura/notarização)  
🚧 Sem pacote para Apple Silicon  
🚧 Sem instalador Linux neste lançamento

## 🏢 Organização

Projeto mantido por **Nyfari**.  
Desenvolvimento focado em qualidade arquitetural, clareza e escala a longo prazo.

## 📜 Licença

Copyright © 2025 Nyfari

Este projeto é licenciado sob a **GNU General Public License v3.0 (GPL-3.0)**.

Você pode usar, estudar, modificar e redistribuir este software, desde que:

- O código-fonte permaneça aberto;
- As obras derivadas também sejam licenciadas sob GPL v3;
- Os devidos créditos sejam mantidos ao projeto original e à Nyfari.

Consulte o arquivo [`LICENSE`](LICENSE) para mais detalhes. Componentes de
terceiros (PresentMon, qrcodegen, PawnIO, Qt, entre outros) estão descritos
em [`THIRD_PARTY.md`](THIRD_PARTY.md). A desinstalação no Windows não remove
o PawnIO, que tem licença própria.
