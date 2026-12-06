$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force C:\Reference | Out-Null
$seed = Get-CimInstance Win32_LogicalDisk -Filter 'DriveType=5' | Where-Object { Test-Path ($_.DeviceID + '\REFERENCE.SEED') } | Select-Object -First 1
if (-not $seed) { throw 'Reference seed CD not found' }
$startup = [ordered]@{
    computer = $env:COMPUTERNAME
    user = $env:USERNAME
    os = (Get-CimInstance Win32_OperatingSystem).Caption
    version = [Environment]::OSVersion.Version.ToString()
    physicalNetworkAdapters = @(Get-CimInstance Win32_NetworkAdapter | Where-Object PhysicalAdapter | Select-Object Name,NetEnabled)
    defaultRoutes = @(Get-NetRoute -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Select-Object InterfaceAlias,NextHop)
    seedDrive = $seed.DeviceID
}
$startup | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 C:\Reference\guest-startup.json
# This agent controls only guest PowerShell via an owner-only UNIX serial socket.
# It exposes no guest TCP service, host filesystem, clipboard or USB passthrough.
$port = [IO.Ports.SerialPort]::new('COM1',115200,[IO.Ports.Parity]::None,8,[IO.Ports.StopBits]::One)
$port.Encoding = [Text.UTF8Encoding]::new($false)
$port.NewLine = "`n"
$port.WriteTimeout = 30000
$port.Open()
$port.WriteLine('{"event":"ready","protocol":1}')
while ($true) {
    $line = $port.ReadLine()
    $request = $null
    try {
        $request = $line | ConvertFrom-Json
        if (-not $request.id -or -not $request.script) { throw 'Expected id and script' }
        $output = @(& ([ScriptBlock]::Create([string]$request.script)) 2>&1 | ForEach-Object { $_ | Out-String -Width 240 }) -join ''
        $response = @{id=$request.id;ok=$true;output=$output}
    } catch {
        $response = @{id=$request.id;ok=$false;error=$_.Exception.Message}
    }
    $port.WriteLine(($response | ConvertTo-Json -Depth 6 -Compress))
}
