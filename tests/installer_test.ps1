# Installs Clippie as a user would, starts it, updates it and removes it again.
# For throwaway machines such as GitHub's: it uses the real install folder.
param([Parameter(Mandatory)] [string] $Installer)
$ErrorActionPreference = 'Stop'

$program = "$env:LOCALAPPDATA\Programs\Clippie\bin\clippie.exe"
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'

function Assert([bool] $condition, [string] $what) {
    if (-not $condition) { throw "failed: $what" }
    Write-Host "ok: $what"
}
# A missing file shows an error box, which also keeps the process alive.
Add-Type -Namespace Native -Name Window -MemberDefinition @'
[DllImport("user32.dll", CharSet = CharSet.Unicode)]
public static extern IntPtr FindWindow(string windowClass, string title);
'@
function Test-Bar { [Native.Window]::FindWindow([NullString]::Value, 'Clippie') -ne [IntPtr]::Zero }
function Install([string] $extra = '') {
    # Not -Wait: that also waits for the Clippie the installer starts.
    $setup = Start-Process $Installer "/VERYSILENT /SUPPRESSMSGBOXES $extra" -PassThru
    $null = $setup.Handle # Without it, the exit code is lost.
    $setup.WaitForExit()
    Assert ($setup.ExitCode -eq 0) 'the installer finishes'
}

if (Test-Path $program) { throw 'Clippie is already installed here' }
# Only what was installed may be used, not the Qt of the build.
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"

Install
foreach ($name in 'README', 'LGPL-3.0', 'GPL-3.0', 'openssl', 'clippie', 'omacut', 'notice') {
    Assert (Test-Path "$env:LOCALAPPDATA\Programs\Clippie\licenses\$name.txt") "it brings the $name license text"
}
Assert (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Clippie.lnk") 'it is in the Start menu'
$clippie = Start-Process $program -PassThru
Start-Sleep 5
Assert (-not $clippie.HasExited -and (Test-Bar)) 'it runs with only its own files'
Assert ((Get-ItemProperty $runKey).Clippie -eq "`"$program`"") 'the first start turns on start at login'
Assert (Test-Path "$env:LOCALAPPDATA\clippie\history.db") 'it saves its history'
$connection = [Net.Sockets.TcpClient]::new('127.0.0.1', 47653)
$secure = [Net.Security.SslStream]::new($connection.GetStream(), $false, { $true })
$secure.AuthenticateAsClient('Clippie')
Assert ($secure.RemoteCertificate.Subject -eq 'CN=Clippie') 'other devices can make an encrypted connection'
$connection.Close()

Start-Sleep 10 # Starting up is allowed to cost something.
$clippie.Refresh()
$before = $clippie.TotalProcessorTime.TotalMilliseconds
Start-Sleep 10
$clippie.Refresh()
$used = $clippie.TotalProcessorTime.TotalMilliseconds - $before
Write-Host ("idle: {0} ms of CPU in 10 s, {1:N0} MB of memory" -f $used, ($clippie.PrivateMemorySize64 / 1MB))
Assert ($used -lt 100) 'it does nothing while idle'

Install
Assert $clippie.HasExited 'an update quits the running Clippie'
$clippie = Start-Process $program -PassThru
Start-Sleep 3
Assert (-not $clippie.HasExited -and (Test-Bar)) 'the updated Clippie runs'

# As Clippie does it itself.
Install '/NORESTART /RELAUNCH=yes'
Start-Sleep 5
Assert $clippie.HasExited 'its own update quits the running Clippie'
Assert (@(Get-Process clippie -ErrorAction SilentlyContinue).Count -eq 1 -and (Test-Bar)) 'its own update starts Clippie again'

Start-Process "$env:LOCALAPPDATA\Programs\Clippie\unins000.exe" '/VERYSILENT' -Wait
Start-Sleep 3
Assert (-not (Test-Path $program)) 'uninstalling removes it'
Assert (-not (Get-ItemProperty $runKey).PSObject.Properties['Clippie']) 'uninstalling turns off start at login'
Assert (Test-Path "$env:LOCALAPPDATA\clippie\history.db") 'uninstalling keeps the history'
