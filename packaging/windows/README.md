# Instalador Windows — NyFusion Monitor

Gera um instalador (e o desinstalador embutido) para distribuir o app em outros PCs Windows 10/11 64 bits.

## Um comando

Na raiz do repositório, com Qt 6.12.1 e o MSVC já instalados:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build-installer.ps1
```

O `.exe` de setup fica em `out\installer\NyFusionMonitor-<versão>-win64-setup.exe` (pasta ignorada pelo git; não commitar binários).

Pré-requisitos para *gerar* o instalador (não são necessários na máquina de destino):

- Visual Studio com MSVC x64 e Ninja (o script chama `vcvars64.bat`)
- Qt em `C:\Qt\6.12.1\msvc2022_64` (ou passe `-QtPrefix`)
- Inno Setup 6: `winget install --id JRSoftware.InnoSetup --scope user`

A versão do instalador é lida de `project(... VERSION ...)` no `CMakeLists.txt` da raiz.

Este script **não** usa o preset de usuário `x64-release` (que hoje configura `RelWithDebInfo`). Ele faz um build dedicado em `out/build/x64-release-dist` com `CMAKE_BUILD_TYPE=Release`.

## O que vai no pacote

- `ny_fusion_monitor.exe` (Release)
- DLLs e plugins do Qt 6 (platforms, styles, tls, imageformats, etc.) via `windeployqt`
- Runtime MSVC em modo *app-local* (as DLLs `vcruntime`/`msvcp` ao lado do exe; instala mesmo sem administrador e sem o vc_redist)
- Módulos PawnIO (`pawnio/*.bin`: IntelMSR, LpcIO)
- O instalador oficial do PawnIO (`PawnIO_setup.exe`, baixado no build a partir de [namazso/PawnIO.Setup](https://github.com/namazso/PawnIO.Setup/releases/latest), com verificação Authenticode e SHA256). O `.exe` do driver **não** é commitado; fica em `third_party/download/pawnio/` (gitignored) e só entra no payload do instalador (extraído para `{tmp}`, não permanece em `{app}`).
- Licenças: GPL-3 do app, PresentMon (MIT), qrcodegen (MIT), PawnIO (GPL-2 + exceção para módulos independentes via IOCTL)

Não vai no pacote: `atiadlxx.dll` (ADL vem do driver da AMD), ADLX, PDBs.

## Opções do instalador

- Idiomas: português (Brasil) e inglês
- Instalação em Program Files (administrador) ou só para o usuário atual
- Atalho no Menu Iniciar; atalho na Área de trabalho (opcional)
- “Iniciar com o Windows (em segundo plano)” (opcional): chave HKCU Run com `--background`
- Página da licença GPL-3 do app, seguida da licença/aviso do PawnIO (GPL-2 + termos próprios)
- Tarefa **“Instalar driver PawnIO (temperatura da CPU, fans)”**: aparece e vem marcada por padrão **somente** na instalação para todos os usuários (administrador) e se o serviço/registro do PawnIO ainda não existir. Roda o setup oficial em silêncio (`PawnIO_setup.exe -install -silent`; códigos 0 = sucesso, 3010 = sucesso com reinício pendente).
- A instalação **somente para o usuário atual** não instala o PawnIO (precisa de administrador) e avisa isso no resumo; instale o PawnIO à parte (https://pawnio.eu ou `winget install -e --id namazso.PawnIO`) ou rode este instalador para todos os usuários.
- Encerra uma instância em execução (`--quit`) antes de instalar/desinstalar
- Pode abrir o app ao terminar

O desinstalador aparece em Aplicativos e recursos. Remove arquivos, atalhos e a entrada Run. **Não remove o PawnIO** (outros apps, como LibreHardwareMonitor ou FanControl, podem usá-lo). Pergunta (padrão: não) se também apaga configurações (`HKCU\Software\Nyfari\NyFusionMonitor`) e logs (`%LOCALAPPDATA%\Nyfari\NyFusionMonitor`). Em modo silencioso, só apaga esses dados com `/REMOVEDATA=1`.

## Firewall

Na instalação **com administrador** (todos os usuários), o script cria uma regra de entrada só para o executável instalado, **rede privada**, TCP 47800 (servidor do app mobile). A desinstalação remove essa regra. A instalação só para o usuário atual não altera o firewall (falta privilégio); o Windows pode perguntar na primeira conexão.

## PawnIO e acesso ao dispositivo

O instalador do NyFusion Monitor **não** força `requireAdministrator` no app (evita UAC a cada abertura e não eleva o atalho nem o autostart HKCU). O device `\Device\PawnIO` normalmente só é acessível por SYSTEM e Administradores (PawnIO 2.2.0 pode expor o device a não-administradores, mas o autor **não recomenda**).

Recomendações, se a temperatura da CPU não aparecer num processo normal:

1. Abrir o NyFusion Monitor **como administrador** quando precisar do sensor; ou
2. Criar uma tarefa agendada de logon com “Executar com privilégios mais altos” apontando para o exe (com `--background` se quiser o autostart); ou
3. (Não recomendado) Ativar no PawnIO a exposição do device a não-administradores.

Este script de build baixa e verifica o setup oficial, mas **não** o executa e **não** liga test-signing na máquina de desenvolvimento. Não use o switch `-unrestricted` do PawnIO (driver com test-signing).
A versão numérica vem de `project(... VERSION ...)` no `CMakeLists.txt` (hoje 0.12.0). O rótulo de pré-lançamento `NY_VERSION_PRERELEASE` (hoje Alpha) entra na exibição: AppVersion "0.12.0 Alpha", UI "v0.12.0 Alpha", e o ficheiro `NyFusionMonitor-0.12.0-alpha-win64-setup.exe`. O recurso de versão do .exe usa ProductVersion "0.12.0 Alpha" e FileVersion numérico 0.12.0.0.

O Qt desta máquina liga `icuuc.dll` do próprio Windows (Windows 10+); essas DLLs não são copiadas para o pacote. O `vc_redist.x64.exe` gerado pelo windeployqt também não entra no instalador — o runtime MSVC vai no modo app-local (`msvcp140.dll`, `vcruntime140.dll`, etc. ao lado do exe).
