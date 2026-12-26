; Instalador do Windows (Inno Setup 6).
;   iscc /DVersion=0.1.0 /DSource="caminho\Zest Studio.exe" /DFFmpeg="pasta do ffmpeg" packaging\windows\installer.iss
[Setup]
AppId={{6B8E3C54-2F0A-4D3B-9C51-7E4A1D90B7A2}
AppName=Zest Studio
AppVersion={#Version}
AppPublisher=Zest Studio
AppPublisherURL=https://github.com/Battestin/zest-studio
DefaultDirName={autopf}\Zest Studio
DefaultGroupName=Zest Studio
DisableProgramGroupPage=yes
LicenseFile=..\..\LICENSE
OutputDir=..\..\dist
OutputBaseFilename=ZestStudio-{#Version}-windows-x64-instalador
SetupIconFile=icon.ico
UninstallDisplayIcon={app}\Zest Studio.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequiredOverridesAllowed=dialog
ChangesAssociations=yes

[Languages]
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#Source}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENCA.txt"
Source: "..\..\native\assets\fonts\*-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#FFmpeg}\ffmpeg.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#FFmpeg}\FFMPEG.txt"; DestDir: "{app}"; Flags: ignoreversion

; duplo clique num projeto abre o Zest
[Registry]
Root: HKA; Subkey: "Software\Classes\.zestproj\OpenWithProgids"; ValueType: string; ValueName: "ZestStudio.Project"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\ZestStudio.Project"; ValueType: string; ValueName: ""; ValueData: "Zest Studio project"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\ZestStudio.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\Zest Studio.exe,0"
Root: HKA; Subkey: "Software\Classes\ZestStudio.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Zest Studio.exe"" ""%1"""

[Icons]
Name: "{group}\Zest Studio"; Filename: "{app}\Zest Studio.exe"
Name: "{autodesktop}\Zest Studio"; Filename: "{app}\Zest Studio.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Zest Studio.exe"; Description: "{cm:LaunchProgram,Zest Studio}"; Flags: nowait postinstall skipifsilent
