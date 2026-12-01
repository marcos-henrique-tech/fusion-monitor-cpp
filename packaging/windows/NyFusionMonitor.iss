; NyFusion Monitor — script do instalador (Inno Setup 6).
; Gerado/atualizado pelo empacotamento em packaging/windows/build-installer.ps1.
; Não commitar o .exe de saída (out/installer/).

#ifndef MyNumericVersion
  #define MyNumericVersion "0.12.0"
#endif
#ifndef MyPreRelease
  #define MyPreRelease "Alpha"
#endif
#ifndef DeployDir
  #error Defina DeployDir (pasta gerada pelo build-installer.ps1)
#endif
#ifndef RepoRoot
  #error Defina RepoRoot (raiz do repositório)
#endif
#ifndef PawnIoSetup
  #error Defina PawnIoSetup (PawnIO_setup.exe oficial, não entra em {app})
#endif

#if MyPreRelease == ""
  #define MyAppVersion MyNumericVersion
  #define MyOutputBase "NyFusionMonitor-" + MyNumericVersion + "-win64-setup"
#else
  #define MyAppVersion MyNumericVersion + " " + MyPreRelease
  #define MyOutputBase "NyFusionMonitor-" + MyNumericVersion + "-" + LowerCase(MyPreRelease) + "-win64-setup"
#endif

#define MyAppName "NyFusion Monitor"
#define MyAppPublisher "Nyfari"
#define MyAppExeName "ny_fusion_monitor.exe"
; Mutex de sessão criado pela instância principal (SingleInstance, Windows).
#define MyAppMutex "Nyfari.NyFusionMonitor"
#define MyFirewallRule "NyFusion Monitor (rede privada)"

[Setup]
AppId={{B8E31F4A-6C2D-4A17-9E5B-3F7C0D92A841}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppCopyright=Copyright (C) 2026 Nyfari. GPL-3.0-or-later
VersionInfoVersion={#MyNumericVersion}.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription={#MyAppName}
VersionInfoCopyright=Copyright (C) 2026 Nyfari. GPL-3.0-or-later
DefaultDirName={autopf}\{#MyAppPublisher}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
LicenseFile={#RepoRoot}\LICENSE
; Licença oficial do PawnIO (GPL-2 + exceção), embutida no instalador.
InfoAfterFile={#RepoRoot}\packaging\windows\licenses\PawnIO-LICENSE.txt
SetupIconFile={#RepoRoot}\src\ui\resources\icons\fm-dark.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
WizardSizePercent=120
ShowLanguageDialog=auto
AppMutex={#MyAppMutex}
CloseApplications=yes
RestartApplications=no
ChangesAssociations=no
OutputDir={#RepoRoot}\out\installer
OutputBaseFilename={#MyOutputBase}
; Sem assinatura de código (não exigido nesta fase).
SignedUninstaller=no
UsedUserAreasWarning=no

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
brazilianportuguese.InfoAfterLabel=Licença do driver PawnIO (GPL-2)
english.InfoAfterLabel=PawnIO driver license (GPL-2)

[CustomMessages]
brazilianportuguese.LaunchAfter=Abrir o NyFusion Monitor agora
brazilianportuguese.CreateDesktop=Criar atalho na Área de trabalho
brazilianportuguese.AutoStart=Iniciar com o Windows (em segundo plano)
brazilianportuguese.RemoveDataPrompt=Remover também as configurações e os logs deste usuário?%n%nIsso apaga as preferências (overlay, pareamento do celular etc.) e a pasta:%n%1
brazilianportuguese.CloseFailed=Feche o NyFusion Monitor e tente novamente.
brazilianportuguese.InstallPawnIO=Instalar driver PawnIO (temperatura da CPU, fans)
brazilianportuguese.PawnIOGroup=Driver de sensores
brazilianportuguese.InstallingPawnIO=Instalando o driver PawnIO…
brazilianportuguese.PawnIOSetupMissing=O instalador oficial do PawnIO não foi encontrado no pacote. Instale o PawnIO à parte em https://pawnio.eu
brazilianportuguese.PawnIOSetupFailed=A instalação do PawnIO não concluiu (código %1). O NyFusion Monitor foi instalado; você pode instalar o PawnIO depois em https://pawnio.eu
brazilianportuguese.PawnIOAlready=PawnIO já está instalado neste computador; o instalador não o altera e a desinstalação deste app também não o remove.
brazilianportuguese.PawnIOPerUser=A instalação só para este usuário não instala o driver PawnIO (é preciso administrador). Para temperatura da CPU, instale o PawnIO à parte (https://pawnio.eu) ou execute este instalador para todos os usuários.
brazilianportuguese.PawnIOWillInstall=O driver PawnIO oficial será instalado em silêncio (-install -silent) se ainda não estiver presente. A desinstalação deste app não remove o PawnIO.
brazilianportuguese.PawnIOSkipped=O driver PawnIO não será instalado (tarefa desmarcada). Você pode instalá-lo depois em https://pawnio.eu. A desinstalação deste app não remove o PawnIO.
english.LaunchAfter=Open NyFusion Monitor now
english.CreateDesktop=Create a desktop shortcut
english.AutoStart=Start with Windows (in the background)
english.RemoveDataPrompt=Also remove this user's settings and logs?%n%nThis deletes preferences (overlay, phone pairing, etc.) and the folder:%n%1
english.CloseFailed=Please close NyFusion Monitor and try again.
english.InstallPawnIO=Install PawnIO driver (CPU temperature, fans)
english.PawnIOGroup=Sensor driver
english.InstallingPawnIO=Installing the PawnIO driver...
english.PawnIOSetupMissing=The official PawnIO setup was not found in this package. Please install PawnIO separately from https://pawnio.eu
english.PawnIOSetupFailed=PawnIO setup did not finish (code %1). NyFusion Monitor is installed; you can install PawnIO later from https://pawnio.eu
english.PawnIOAlready=PawnIO is already installed on this computer; this setup will not change it, and uninstalling this app will not remove it.
english.PawnIOPerUser=A per-user install cannot install the PawnIO driver (administrator rights are required). For CPU temperature, install PawnIO separately (https://pawnio.eu) or run this setup for all users.
english.PawnIOWillInstall=The official PawnIO driver will be installed silently (-install -silent) if it is not already present. Uninstalling this app does not remove PawnIO.
english.PawnIOSkipped=The PawnIO driver will not be installed (task unchecked). You can install it later from https://pawnio.eu. Uninstalling this app does not remove PawnIO.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktop}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "{cm:AutoStart}"; Flags: unchecked
; Marcada por padrão só na instalação all-users (administrador) e se o PawnIO ainda não existe.
; Em modo por usuário a tarefa nem aparece (precisa de admin para instalar o driver).
Name: "installpawnio"; Description: "{cm:InstallPawnIO}"; GroupDescription: "{cm:PawnIOGroup}"; Check: ShouldOfferPawnIoTask

[Files]
Source: "{#DeployDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
; Setup oficial do PawnIO: só no payload do instalador, extraído para {tmp}, não fica em {app}.
Source: "{#PawnIoSetup}"; DestDir: "{tmp}"; DestName: "PawnIO_setup.exe"; Flags: deleteafterinstall

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Comment: "{#MyAppName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
; Autostart alinhado ao modo já suportado pelo app (--background: captura + bandeja, sem abrir a janela).
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "{#MyAppName}"; ValueData: """{app}\{#MyAppExeName}"" --background"; Flags: uninsdeletevalue; Tasks: autostart

[Run]
; Regra de firewall só na instalação com administrador (todos os usuários).
; Rede privada apenas; a desinstalação remove a mesma regra. Não altera outras regras.
Filename: "{sys}\netsh.exe"; \
    Parameters: "advfirewall firewall delete rule name=""{#MyFirewallRule}"""; \
    Flags: runhidden waituntilterminated; \
    StatusMsg: "Firewall…"; \
    Check: IsAdminInstallMode
Filename: "{sys}\netsh.exe"; \
    Parameters: "advfirewall firewall add rule name=""{#MyFirewallRule}"" dir=in action=allow program=""{app}\{#MyAppExeName}"" enable=yes profile=private protocol=tcp localport=47800 description=""Permite que o app mobile conecte ao NyFusion Monitor na rede privada (TCP 47800)."""; \
    Flags: runhidden waituntilterminated; \
    Check: IsAdminInstallMode
Filename: "{app}\{#MyAppExeName}"; \
    Description: "{cm:LaunchAfter}"; \
    Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallRun]
Filename: "{sys}\netsh.exe"; \
    Parameters: "advfirewall firewall delete rule name=""{#MyFirewallRule}"""; \
    Flags: runhidden waituntilterminated; \
    RunOnceId: "RemoveNyFusionFirewall"; \
    Check: IsAdminInstallMode

[Code]
const
  AppExeName = '{#MyAppExeName}';
  AppMutexName = '{#MyAppMutex}';
  { ERROR_SUCCESS_REBOOT_REQUIRED — documentado no PawnIO 2.2.0 para modo silencioso. }
  ERROR_SUCCESS_REBOOT_REQUIRED = 3010;

var
  PawnIoNeedsRestart: Boolean;

function IsPawnIoAlreadyInstalled: Boolean;
begin
  { Serviço ou chave de desinstalação (HKLM, visão nativa 64 bits deste setup). }
  Result := RegKeyExists(HKLM, 'SYSTEM\CurrentControlSet\Services\PawnIO')
    or RegKeyExists(HKLM, 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO');
end;

function ShouldOfferPawnIoTask: Boolean;
begin
  Result := IsAdminInstallMode and (not IsPawnIoAlreadyInstalled);
end;

procedure InstallPawnIoIfRequested;
var
  ResultCode: Integer;
  SetupPath: String;
begin
  if not IsAdminInstallMode then
    Exit;
  if not WizardIsTaskSelected('installpawnio') then
    Exit;
  if IsPawnIoAlreadyInstalled then
    Exit;

  SetupPath := ExpandConstant('{tmp}\PawnIO_setup.exe');
  if not FileExists(SetupPath) then
  begin
    MsgBox(CustomMessage('PawnIOSetupMissing'), mbError, MB_OK);
    Exit;
  end;

  WizardForm.StatusLabel.Caption := CustomMessage('InstallingPawnIO');
  if not Exec(SetupPath, '-install -silent', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
  begin
    MsgBox(FmtMessage(CustomMessage('PawnIOSetupFailed'), [SysErrorMessage(ResultCode)]), mbError, MB_OK);
    Exit;
  end;

  if ResultCode = ERROR_SUCCESS_REBOOT_REQUIRED then
    PawnIoNeedsRestart := True
  else if ResultCode <> 0 then
    MsgBox(FmtMessage(CustomMessage('PawnIOSetupFailed'), [IntToStr(ResultCode)]), mbError, MB_OK);
end;

function NeedRestart: Boolean;
begin
  Result := PawnIoNeedsRestart;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := MemoDirInfo + NewLine + NewLine + MemoGroupInfo;
  if MemoTasksInfo <> '' then
    Result := Result + NewLine + NewLine + MemoTasksInfo;

  Result := Result + NewLine + NewLine;
  if not IsAdminInstallMode then
    Result := Result + CustomMessage('PawnIOPerUser')
  else if IsPawnIoAlreadyInstalled then
    Result := Result + CustomMessage('PawnIOAlready')
  else if WizardIsTaskSelected('installpawnio') then
    Result := Result + CustomMessage('PawnIOWillInstall')
  else
    Result := Result + CustomMessage('PawnIOSkipped');
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
    InstallPawnIoIfRequested;
end;


function IsProcessRunning(const FileName: String): Boolean;
var
  WbemLocator, WbemServices, WbemObjectSet: Variant;
begin
  Result := False;
  try
    WbemLocator := CreateOleObject('WbemScripting.SWbemLocator');
    WbemServices := WbemLocator.ConnectServer('.', 'root\CIMV2');
    WbemObjectSet := WbemServices.ExecQuery(
      'SELECT ProcessId FROM Win32_Process WHERE Name=''' + FileName + '''');
    if not VarIsNull(WbemObjectSet) then
      Result := WbemObjectSet.Count > 0;
  except
    Result := CheckForMutexes(AppMutexName);
  end;
end;

procedure RequestQuit(const ExePath: String);
var
  ResultCode: Integer;
begin
  if (ExePath <> '') and FileExists(ExePath) then
    Exec(ExePath, '--quit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

procedure QuitRunningInstances;
var
  WbemLocator, WbemServices, WbemObjectSet, Process: Variant;
  I: Integer;
  ExePath: String;
  Waited: Integer;
  TmpExe: String;
begin
  { Pede o encerramento gracioso (--quit) a cada cópia em execução. }
  try
    WbemLocator := CreateOleObject('WbemScripting.SWbemLocator');
    WbemServices := WbemLocator.ConnectServer('.', 'root\CIMV2');
    WbemObjectSet := WbemServices.ExecQuery(
      'SELECT ExecutablePath FROM Win32_Process WHERE Name=''' + AppExeName + '''');
    if not VarIsNull(WbemObjectSet) then
    begin
      for I := 0 to WbemObjectSet.Count - 1 do
      begin
        Process := WbemObjectSet.ItemIndex(I);
        try
          ExePath := Process.ExecutablePath;
        except
          ExePath := '';
        end;
        RequestQuit(ExePath);
      end;
    end;
  except
  end;

  { Fallback: a instância em execução aceita --quit de qualquer cópia do exe (canal local). }
  if IsProcessRunning(AppExeName) then
  begin
    if FileExists(ExpandConstant('{app}\' + AppExeName)) then
      RequestQuit(ExpandConstant('{app}\' + AppExeName))
    else
    begin
      try
        ExtractTemporaryFile(AppExeName);
        TmpExe := ExpandConstant('{tmp}\' + AppExeName);
        RequestQuit(TmpExe);
      except
      end;
    end;
  end;

  Waited := 0;
  while IsProcessRunning(AppExeName) and (Waited < 10000) do
  begin
    Sleep(250);
    Waited := Waited + 250;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  NeedsRestart := False;
  Result := '';
  QuitRunningInstances;
  if IsProcessRunning(AppExeName) then
    Result := CustomMessage('CloseFailed');
end;

function InitializeUninstall(): Boolean;
begin
  Result := True;
  QuitRunningInstances;
  if IsProcessRunning(AppExeName) then
  begin
    MsgBox(CustomMessage('CloseFailed'), mbError, MB_OK);
    Result := False;
  end;
end;

function WantsRemoveUserData: Boolean;
var
  DataDir: String;
  Param: String;
begin
  DataDir := ExpandConstant('{localappdata}\Nyfari\NyFusionMonitor');
  Param := ExpandConstant('{param:REMOVEDATA|0}');
  if UninstallSilent then
  begin
    Result := (Param = '1') or (CompareText(Param, 'yes') = 0) or (CompareText(Param, 'true') = 0);
    Exit;
  end;
  Result := MsgBox(FmtMessage(CustomMessage('RemoveDataPrompt'), [DataDir]),
    mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES;
end;

procedure RemoveUserData;
var
  DataDir, ParentDir: String;
begin
  DataDir := ExpandConstant('{localappdata}\Nyfari\NyFusionMonitor');
  ParentDir := ExpandConstant('{localappdata}\Nyfari');
  if DirExists(DataDir) then
    DelTree(DataDir, True, True, True);
  { Remove HKCU\Software\Nyfari\NyFusionMonitor; não mexe em outras chaves Nyfari. }
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Nyfari\NyFusionMonitor');
  if DirExists(ParentDir) then
    RemoveDir(ParentDir);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    QuitRunningInstances;
    if WantsRemoveUserData then
      RemoveUserData;
  end;
end;
