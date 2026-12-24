; EPINOX SHUTTER FX - instalador Windows (Inno Setup 6)
; Uso (o CI faz isso): ISCC /DAppVersion=0.1.0 /DVst3Dir=<pasta com "EPINOX SHUTTER FX.vst3"> EpinoxShutterFX.iss

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef Vst3Dir
  #define Vst3Dir "..\..\build\EpinoxShutterFX_artefacts\Release\VST3"
#endif

[Setup]
AppId={{6E2C9A41-7B3D-4F5E-A1C8-2D9F0E5B7A13}
AppName=EPINOX SHUTTER FX
AppVersion={#AppVersion}
AppVerName=EPINOX SHUTTER FX {#AppVersion}
AppPublisher=EPINOX MUSIC
AppPublisherURL=https://epinoxmusic.com
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
Uninstallable=yes
UninstallDisplayName=EPINOX SHUTTER FX (VST3)
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 (1607) ou mais novo: minimo do JUCE usado no build
MinVersion=10.0.14393
PrivilegesRequired=admin
OutputDir=..\..\installer-out
OutputBaseFilename=EPINOX-SHUTTER-FX-v{#AppVersion}-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[InstallDelete]
; remove copia antiga antes de instalar (evita sobra de arquivos de versoes anteriores)
Type: filesandordirs; Name: "{commoncf64}\VST3\EPINOX SHUTTER FX.vst3"

[Files]
Source: "{#Vst3Dir}\EPINOX SHUTTER FX.vst3\*"; DestDir: "{commoncf64}\VST3\EPINOX SHUTTER FX.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Messages]
pt.FinishedLabel=Instalacao concluida. Abra o Ableton Live, va em Preferencias > Plug-ins e clique em Rescan. O EPINOX SHUTTER FX aparece em Plug-ins > VST3 > EPINOX MUSIC.
en.FinishedLabel=Done. Open Ableton Live, go to Settings > Plug-ins and click Rescan.
