# Componentes de terceiros

O NyFusion Monitor é distribuído sob a **GPL-3.0-or-later**. Este arquivo lista
as bibliotecas e componentes externos com que o programa interage e como cada
um é obtido. Nenhum SDK proprietário é versionado neste repositório.

## AMD Display Library (ADL) — backend padrão de GPU AMD no Windows

- Acessada em tempo de execução pela `atiadlxx.dll` que acompanha o driver AMD
  (`%SystemRoot%\System32`). A DLL **não** é redistribuída.
- O projeto usa apenas declarações próprias e mínimas (tipos, constantes e
  assinaturas) em `src/infrastructure/windows/readers/gpu/AdlApi.hpp`. Os
  valores foram conferidos com os headers públicos da ADL
  (GPUOpen `display-library`, texto MIT). Nenhum arquivo, exemplo ou código do
  pacote do SDK da ADL foi copiado.

## AMD Device Library eXtra (ADLX) — backend OPCIONAL

- Desligado por padrão (`-DNY_ENABLE_ADLX=OFF`).
- O SDK ADLX é coberto pela licença proprietária da AMD, que não é compatível
  com a distribuição de binários GPL-3. Quando ligado, os headers/helper do SDK
  são baixados no configure para o diretório de build (nunca versionados) e a
  `amdadlx64.dll` do driver é carregada em tempo de execução.
- Ligar o ADLX é escolha de quem compila (por exemplo, builds pessoais). Não
  distribua binários compilados com `NY_ENABLE_ADLX=ON`.

## PawnIO (opcional, sensores de CPU / Super I/O no Windows)

- Driver: instalado pelo próprio usuário (`PawnIO_setup.exe`, pawnio.eu). O
  programa não instala nem redistribui o driver e se comunica com ele apenas
  pela interface de IOCTL do device (`\Device\PawnIO`), uso coberto pela exceção
  da licença do PawnIO (GPL-2.0-or-later) para módulos independentes.
- Módulos `IntelMSR.bin` e `LpcIO.bin` (projeto PawnIO.Modules, **LGPL-2.1**):
  baixados no configure (`NY_FETCH_PAWNIO_MODULES`, versão fixa e verificada
  por SHA-256) e copiados para `bin/<config>/pawnio/` junto com o `COPYING`.

## Intel PresentMon — PresentData (FPS / frametime no Windows)

- Licença **MIT** (Copyright Intel Corporation; alguns arquivos também
  NVIDIA Corporation), compatível com a GPL-3.0.
- Ligado por padrão (`-DNY_ENABLE_PRESENTMON=ON`). Os fontes da biblioteca
  `PresentData` (consumidor ETW) e três headers puros de
  `IntelPresentMon/CommonUtilities` (`Meta.h`, `Hash.h/.cpp`,
  `SampleStatistics.h`) são baixados no configure, do commit fixo
  `e13fce6acdb55a808fd8318175a56863e532d95f` (tag v2.6.0), para
  `<build>/_deps/presentmon/` e **nunca são versionados**. O `LICENSE.txt`
  original é copiado para `bin/<config>/licenses/PresentMon-LICENSE.txt`.
- Os headers de log/exceção/espera da CommonUtilities são substituídos por shims
  próprios (`src/infrastructure/windows/frame/presentmon_shim/`, GPL-3).
- Usado **em processo**: o programa abre sua própria sessão ETW realtime
  (`NyFusionMonitor_PresentMon`). O `PresentMonService` / SDK `PresentMonAPI2`
  **não** é usado nem instalado.
- Requisito em tempo de execução: administrador ou membro do grupo
  "Usuários de log de desempenho" (Performance Log Users). Sem isso FPS e
  frametime ficam vazios e o motivo é registrado no log.

## LibreHardwareMonitor (opcional, Windows)

- Processo separado (MPL-2.0). O programa apenas lê o namespace WMI
  `root\LibreHardwareMonitor` quando o LHM está em execução; nenhum código do
  LHM é incorporado.

## Qt 6

- Usado sob a licença LGPL-3.0 / GPL-3.0 do Qt (vinculação dinâmica).

## Inter (fonte da interface)

- Licença **SIL Open Font License 1.1** (Copyright 2016 The Inter Project Authors, https://github.com/rsms/inter).
- As variantes Regular, Medium, SemiBold e Bold (TTF, Inter 4.1) são embutidas em
  `src/ui/resources/fonts/` e registadas no arranque via `QFontDatabase`.
- A licença completa está em `src/ui/resources/fonts/OFL.txt`.

**Nota de distribuição:** o instalador Windows inclui o PawnIO_setup.exe oficial como payload, embora o aplicativo não incorpore o driver em seu código. A distribuição deve ser avaliada separadamente; ver docs/release-compliance.md.
