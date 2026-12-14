$ErrorActionPreference = 'Stop'
$toolsRoot = Join-Path $PSScriptRoot '.tools'
New-Item -ItemType Directory -Force $toolsRoot | Out-Null
function Fetch($url,$file) { if (!(Test-Path $file)) { & curl.exe -fL --retry 2 --silent --show-error $url -o $file; if ($LASTEXITCODE) { throw "Download failed: $url" } } }
if (!(Test-Path "$toolsRoot\jdk")) {
 Fetch 'https://api.adoptium.net/v3/binary/latest/17/ga/windows/x64/jdk/hotspot/normal/eclipse' "$toolsRoot\jdk.zip"
 Expand-Archive "$toolsRoot\jdk.zip" "$toolsRoot\java-extract" -Force
 $jdkFolder = Get-ChildItem "$toolsRoot\java-extract" -Directory | Select-Object -First 1
 Move-Item -LiteralPath $jdkFolder.FullName -Destination "$toolsRoot\jdk"
}
$env:JAVA_HOME = "$toolsRoot\jdk"
$env:PATH = "$env:JAVA_HOME\bin;$env:PATH"
$env:GRADLE_USER_HOME = "$toolsRoot\gradle-cache"
$env:ANDROID_USER_HOME = "$toolsRoot\android-user"
$env:ANDROID_HOME = "$toolsRoot\sdk"
if (!(Test-Path "$toolsRoot\gradle-8.11.1\bin\gradle.bat")) {
 Fetch 'https://services.gradle.org/distributions/gradle-8.11.1-bin.zip' "$toolsRoot\gradle.zip"
 Expand-Archive "$toolsRoot\gradle.zip" $toolsRoot -Force
}
if (!(Test-Path "$env:ANDROID_HOME\cmdline-tools\latest\bin\sdkmanager.bat")) {
 Fetch 'https://dl.google.com/android/repository/commandlinetools-win-13114758_latest.zip' "$toolsRoot\android-tools.zip"
 Expand-Archive "$toolsRoot\android-tools.zip" "$toolsRoot\sdk-extract" -Force
 New-Item -ItemType Directory -Force "$env:ANDROID_HOME\cmdline-tools" | Out-Null
 Move-Item -LiteralPath "$toolsRoot\sdk-extract\cmdline-tools" -Destination "$env:ANDROID_HOME\cmdline-tools\latest"
}
$sdkManager = "$env:ANDROID_HOME\cmdline-tools\latest\bin\sdkmanager.bat"
(1..100 | ForEach-Object {'y'}) | & $sdkManager --sdk_root=$env:ANDROID_HOME --licenses
& $sdkManager --sdk_root=$env:ANDROID_HOME 'platforms;android-35' 'build-tools;35.0.0'
if ($LASTEXITCODE) { throw 'SDK setup failed' }
Push-Location $PSScriptRoot
try {
 & "$toolsRoot\gradle-8.11.1\bin\gradle.bat" --no-daemon --console=plain assembleDebug
 if ($LASTEXITCODE) { throw 'Android build failed' }
 Copy-Item 'app\build\outputs\apk\debug\app-debug.apk' 'Kalem-Kamera.apk' -Force
} finally { Pop-Location }
