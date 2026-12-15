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
$image = Join-Path $vm 'image'      # mkqnximage wants a folder of its own
$key = Join-Path $vm 'ssh_key'
$evidence = Join-Path $root 'evidence'
$vmrun = 'C:\Program Files (x86)\VMware\VMware Workstation\vmrun.exe'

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
    Push-Location $image
    try { cmd.exe /d /c "mkqnximage $($Options -join ' ')" } finally { Pop-Location }
}
# VMware's DHCP leases know the address at once. mkqnximage --getip needs multicast DNS, and
# takes a minute to give up when that is blocked, so it is only the fallback.
function Get-TargetIp {
    if ($Ip) { return $Ip }
    $vmx = Get-ChildItem -Path (Join-Path $image 'local') -Recurse -Filter '*.vmx' -ErrorAction SilentlyContinue | Select-Object -First 1
    $leases = 'C:\ProgramData\VMware\vmnetdhcp.leases'
    if ($vmx -and (Test-Path $leases)) {
        $line = Select-String -Path $vmx.FullName -Pattern 'ethernet0\.(generatedAddress|address)\s*=\s*"([0-9a-fA-F:]{17})"' | Select-Object -First 1
        if ($line) {
            $mac = $line.Matches[0].Groups[2].Value
            $blocks = [regex]::Matches((Get-Content -Raw $leases), '(?s)lease\s+(\S+)\s*\{(.*?)\}')
            # The newest lease wins. One that has run out belongs to an earlier start of the machine.
            $mine = $blocks | Where-Object { $_.Groups[2].Value -match [regex]::Escape($mac) } | ForEach-Object {
                if ($_.Groups[2].Value -match 'ends\s+\d\s+([\d/]+ [\d:]+)') {
                    [pscustomobject]@{ Ip = $_.Groups[1].Value; Ends = [datetime]::ParseExact($Matches[1], 'yyyy/MM/dd HH:mm:ss', [cultureinfo]::InvariantCulture) }
                }
            } | Sort-Object Ends | Select-Object -Last 1
            if ($mine -and $mine.Ends -gt [datetime]::UtcNow) { return $mine.Ip }
        }
    }
    $found = Invoke-Mkqnximage @('--getip') | Select-String -Pattern '\b\d{1,3}(\.\d{1,3}){3}\b' | Select-Object -Last 1
    if ($found) { return $found.Matches[0].Value }
    throw 'Cannot find the address of the target. Log in on its console (root / root), run ifconfig, and pass -Ip.'
}
function Test-Ssh([string]$Address) {
    $tcp = New-Object Net.Sockets.TcpClient
    try { return $tcp.ConnectAsync($Address, 22).Wait(3000) } catch { return $false } finally { $tcp.Close() }
}
# The scripts run in the project folder, so a relative key path avoids all quoting trouble.
function Invoke-OnTarget([string]$Script) {
    $address = Get-TargetIp
    $env:LP_SSH_KEY = 'vm/ssh_key'
    Invoke-Bash "$Script $address"
}

function Invoke-Check {
    $ok = $true
    foreach ($step in @(
            @('Folder name', { if ($root -match '\s') { throw "move the project to a path without spaces: $root" }; $root }),
            @('QNX SDP 8.0', { Find-Sdp }),
            @('Git for Windows', { Find-Bash }),
            @('qcc', { Import-SdpEnvironment; (Get-Command qcc).Source }),
            @('mkqnximage', { (Get-Command mkqnximage -ErrorAction Stop).Source }),
            @('VMware Workstation', { if (Test-Path $vmrun) { $vmrun } else { throw 'vmrun.exe not found' } }))) {
        try { '{0,-20} ok       {1}' -f $step[0], (& $step[1]) } catch { $ok = $false; '{0,-20} MISSING  {1}' -f $step[0], $_.Exception.Message }
    }
    if (-not $ok) { throw 'Something is missing, see above.' }
}
function Invoke-Build {
    Import-SdpEnvironment
    New-Item -ItemType Directory -Force $evidence | Out-Null
    Invoke-Bash 'set -o pipefail; sh scripts/build-qnx.sh 2>&1 | tee evidence/00_build.txt'
    if ($LASTEXITCODE -ne 0) { throw 'The build failed. The output is in evidence\00_build.txt' }
}
function Invoke-Boot {
    Import-SdpEnvironment
    New-Item -ItemType Directory -Force $image, $evidence | Out-Null
    # A key of its own, kept in vm\ (which git ignores), so your personal keys are not involved.
    if (-not (Test-Path $key)) {
        Invoke-Bash "ssh-keygen -q -t ed25519 -N '' -C linproc-test-vm -f vm/ssh_key"
        if ($LASTEXITCODE -ne 0) { throw 'ssh-keygen failed' }
    }
    $vmx = Join-Path $image 'local\vmware_files\vmware.vmx'
    if (-not (Test-Path (Join-Path $image 'output\disk-vmware.vmdk'))) {
        # The emulated IDE disk can take longer to appear than the 5 seconds the image waits by
        # default. The image then starts without its file systems. This local snippet waits longer.
        New-Item -ItemType Directory -Force (Join-Path $image 'local\snippets') | Out-Null
        [IO.File]::WriteAllText((Join-Path $image 'local\snippets\definitions.zz_disk_wait'), "#undef __DEVB_OPTS__`n#define __DEVB_OPTS__ ; waitfor /dev/hd0 90`n")
        # --sshd-pregen=no: on Windows, generating the host keys here stops at a hidden prompt.
        Invoke-Checked 'mkqnximage' { Invoke-Mkqnximage @('--type=vmware', '--arch=x86_64', '--hostname=linproc', "--ssh-ident=$($key -replace '\\', '/').pub", '--sshd-pregen=no', '--force') }
        # The template asks for nested virtualization. VMware refuses that, and the whole start,
        # when Hyper-V is active (Docker and WSL use it). LinProc does not need it.
        $text = (Get-Content -Raw $vmx) -replace 'vhv\.enable = "TRUE"', 'vhv.enable = "FALSE"'
        [IO.File]::WriteAllText($vmx, $text)
    }
    if (-not ((& $vmrun list) -match [regex]::Escape($vmx))) { Invoke-Checked 'Starting the virtual machine' { & $vmrun start $vmx nogui } }
    # Usually seconds. With Hyper-V active VMware loads the image very slowly: 5 to 8 minutes were seen.
    'Waiting for QNX to start. If Hyper-V is active on this PC this can take up to ten minutes. Until then, "Failed to find address" is normal.'
    $given = $Ip
    $giveUp = (Get-Date).AddMinutes(15)
    while ($true) {
        try { $address = Get-TargetIp } catch { $address = $null }
        if ($address -and (Test-Ssh $address)) { break }
        if ((Get-Date) -gt $giveUp) { throw "QNX did not answer on ssh within 15 minutes (last address: $address). Open $vmx in VMware to see its screen." }
        Start-Sleep -Seconds 5
    }
    if (-not $given) { $script:Ip = $address }
    Invoke-OnTarget 'bash tests/target/wait_and_record.sh'
    if ($LASTEXITCODE -ne 0) { throw 'The virtual machine started, but ssh to it does not work.' }
    "QNX is running at $address"
}
function Invoke-Gate {
    Invoke-OnTarget 'bash tests/target/run_gate.sh'
    if ($LASTEXITCODE -eq 3) { 'WARNING: LinProc cannot overlay /proc here, so -p will not work. The tests go on without it. See evidence\01_gate.txt' }
    elseif ($LASTEXITCODE -ne 0) { throw 'The gate did not pass. See evidence\01_gate.txt' }
}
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
