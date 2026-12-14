<#
Builds LinProc on Windows, boots QNX 8.0 in VMware Workstation and runs the tests.
Needs QNX SDP 8.0 for Windows, VMware Workstation and Git for Windows (for bash and ssh).

  scripts\qnx.ps1 check               is everything that is needed installed?
  scripts\qnx.ps1 build               cross compile into build\qnx
  scripts\qnx.ps1 boot                create the QNX image in vm\ (first time) and start it
  scripts\qnx.ps1 gate                can a process add files inside /proc on this QNX?
  scripts\qnx.ps1 test                run the acceptance tests on the target
  scripts\qnx.ps1 demo                record the sample outputs for the README (three minutes)
  scripts\qnx.ps1 all                 all of the above, in that order
  scripts\qnx.ps1 shell               open a root shell on the target
  scripts\qnx.ps1 stop                stop the virtual machine

  -Sdp D:\qnx800    where the SDP is (default: $env:QNX_SDP, D:\qnx800, then your home folder)
  -Ip 192.168.x.y   the target's address, if it cannot be found automatically
#>
param(
    [Parameter(Position = 0)][ValidateSet('check', 'build', 'boot', 'gate', 'test', 'demo', 'all', 'shell', 'stop')][string]$Action = 'check',
    [string]$Sdp,
    [string]$Ip
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$vm = Join-Path $root 'vm'
$key = Join-Path $vm 'ssh_key'
$evidence = Join-Path $root 'evidence'

function Find-Sdp {
    foreach ($dir in @($Sdp, $env:QNX_SDP, 'D:\qnx800', "$env:USERPROFILE\qnx800", 'C:\qnx800')) {
        if ($dir -and (Test-Path (Join-Path $dir 'qnxsdp-env.bat'))) { return $dir }
    }
    throw 'QNX SDP 8.0 not found. Install it with QNX Software Center, then pass its folder: -Sdp D:\qnx800'
}
function Find-Bash {
    $git = Get-Command git.exe -ErrorAction SilentlyContinue
    $candidates = @('C:\Program Files\Git\bin\bash.exe')
    if ($git) { $candidates += Join-Path (Split-Path -Parent (Split-Path -Parent $git.Source)) 'bin\bash.exe' }
    foreach ($b in $candidates) { if (Test-Path $b) { return $b } }
    throw 'Git for Windows not found (its bash and ssh run the tests).'
}
# qnxsdp-env.bat only changes the environment of its own cmd.exe, so copy the result here.
function Import-SdpEnvironment {
    $bat = Join-Path (Find-Sdp) 'qnxsdp-env.bat'
    foreach ($line in (cmd.exe /d /c "call `"$bat`" >nul && set")) {
        if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
    if (-not (Get-Command qcc -ErrorAction SilentlyContinue)) { throw "qcc is not on the PATH after $bat" }
}
function Invoke-Checked([string]$What, [scriptblock]$Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)" }
}
function Invoke-Bash([string]$Script) {
    Push-Location $root
    try { & (Find-Bash) -c $Script } finally { Pop-Location }
}
function Invoke-Mkqnximage([string[]]$Options) {
    Push-Location $vm
    try { cmd.exe /d /c "mkqnximage $($Options -join ' ')" } finally { Pop-Location }
}
# mkqnximage --getip needs multicast DNS. If that is blocked, VMware's DHCP leases know the address.
function Get-TargetIp {
    if ($Ip) { return $Ip }
    $found = Invoke-Mkqnximage @('--getip') | Select-String -Pattern '\b\d{1,3}(\.\d{1,3}){3}\b' | Select-Object -Last 1
    if ($found) { return $found.Matches[0].Value }
    $vmx = Get-ChildItem -Path (Join-Path $vm 'local') -Recurse -Filter '*.vmx' -ErrorAction SilentlyContinue | Select-Object -First 1
    $leases = 'C:\ProgramData\VMware\vmnetdhcp.leases'
    if ($vmx -and (Test-Path $leases)) {
        $mac = (Select-String -Path $vmx.FullName -Pattern 'ethernet0\.(generatedAddress|address)\s*=\s*"([0-9a-fA-F:]{17})"' | Select-Object -First 1).Matches.Groups[2].Value
        if ($mac) {
            $blocks = [regex]::Matches((Get-Content -Raw $leases), '(?s)lease\s+(\S+)\s*\{(.*?)\}')
            $mine = $blocks | Where-Object { $_.Groups[2].Value -match [regex]::Escape($mac) } | Select-Object -Last 1
            if ($mine) { return $mine.Groups[1].Value }
        }
    }
    throw 'Cannot find the address of the target. Log in on its console (root / root), run ifconfig, and pass -Ip.'
}
function Invoke-OnTarget([string]$Script) {
    Invoke-OnTarget 'bash tests/target/wait_and_record.sh'
    if ($LASTEXITCODE -ne 0) { throw 'The virtual machine started, but ssh to it does not work.' }
}
function Invoke-Gate { Invoke-OnTarget 'bash tests/target/run_gate.sh'; if ($LASTEXITCODE -ne 0) { throw 'The gate did not pass completely. See evidence\01_gate.txt' } }
function Invoke-Test { Invoke-OnTarget 'bash tests/target/run_target_tests.sh'; if ($LASTEXITCODE -ne 0) { throw 'Some tests failed. See evidence\target_tests.log' } }
function Invoke-Demo { Invoke-OnTarget 'bash tests/target/run_demo.sh' }

switch ($Action) {
    'check' { Invoke-Check }
    'build' { Invoke-Build }
    'boot' { Invoke-Boot }
    'gate' { Import-SdpEnvironment; Invoke-Gate }
    'test' { Import-SdpEnvironment; Invoke-Test }
    'demo' { Import-SdpEnvironment; Invoke-Demo }
    'all' { Invoke-Check; Invoke-Build; Invoke-Boot; Invoke-Gate; Invoke-Test; Invoke-Demo }
    'shell' { Import-SdpEnvironment; Invoke-OnTarget 'ssh -t -i $LP_SSH_KEY -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -l root' }
    'stop' { Import-SdpEnvironment; Invoke-Mkqnximage @('--stop') }
}
