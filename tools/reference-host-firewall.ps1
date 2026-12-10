param([ValidateSet('Install','Remove')][string]$Action = 'Install')
$ErrorActionPreference = 'Stop'
$root = 'C:\Users\mman9\AppData\Local\GrandMA2Reference'
$exe = Join-Path $root 'host-onpc\gma2onpc.exe'
$names = @('GrandMA2ReferenceOffline-In','GrandMA2ReferenceOffline-Out')
$receipt = Join-Path $root 'host-firewall.json'
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Elevation is required only to configure these two application-scoped firewall rules'
}
if ($Action -eq 'Remove') {
    $running = Get-CimInstance Win32_Process -Filter "Name='gma2onpc.exe'" | Where-Object ExecutablePath -eq $exe
    if ($running) { throw 'Stop the reference process before removing its network protection' }
    foreach ($name in $names) {
        $rule = Get-NetFirewallRule -Name $name -ErrorAction SilentlyContinue
        if ($rule) {
            $app = $rule | Get-NetFirewallApplicationFilter
            if ($app.Program -ne $exe) { throw 'Rule path differs; refusing to modify another rule' }
            $rule | Remove-NetFirewallRule
        }
    }
    @{state='removed';program=$exe} | ConvertTo-Json | Set-Content -Encoding UTF8 $receipt
    exit 0
}
if ((Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash.ToLowerInvariant() -ne '06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924') {
    throw 'Reference executable hash mismatch'
}
$profiles = @(Get-NetFirewallProfile -PolicyStore ActiveStore)
if ($profiles.Count -ne 3 -or @($profiles | Where-Object { -not $_.Enabled }).Count) {
    throw 'Not all firewall profiles are enabled; no global settings will be changed'
}
foreach ($name in $names) {
    if (Get-NetFirewallRule -Name $name -ErrorAction SilentlyContinue) { throw 'Existing reference rule; inspect before reuse' }
}
try {
    foreach ($direction in @('Inbound','Outbound')) {
        $suffix = if ($direction -eq 'Inbound') {'In'} else {'Out'}
        New-NetFirewallRule -Name "GrandMA2ReferenceOffline-$suffix" -DisplayName "grandMA2 reference copy: temporary offline $direction" -Direction $direction -Action Block -Enabled True -Profile Any -Program $exe | Out-Null
    }
    $active = @($names | ForEach-Object { Get-NetFirewallRule -PolicyStore ActiveStore -Name $_ })
    if ($active.Count -ne 2 -or @($active | Where-Object { $_.Enabled -ne 'True' -or $_.Action -ne 'Block' }).Count) { throw 'Active network blocking was not confirmed' }
    foreach ($rule in $active) {
        if (($rule | Get-NetFirewallApplicationFilter).Program -ne $exe) { throw 'Active rule program mismatch' }
    }
    @{state='blocked';program=$exe;rules=$names;profiles='all';verifiedUtc=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json -Depth 3 | Set-Content -Encoding UTF8 $receipt
} catch {
    foreach ($name in $names) { Get-NetFirewallRule -Name $name -ErrorAction SilentlyContinue | Remove-NetFirewallRule -ErrorAction SilentlyContinue }
    @{state='failed';error=$_.Exception.Message} | ConvertTo-Json | Set-Content -Encoding UTF8 $receipt
    throw
}
