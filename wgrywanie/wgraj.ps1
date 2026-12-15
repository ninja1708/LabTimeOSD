# Wgrywa gotowe programy z folderu firmware do plytek LabTimeOSD (XIAO ESP32-C5).
# Uruchom przez WGRAJ.bat. Bez okna: wgraj.ps1 -Plytka rssi|wifi -Port COM3
#
# Zapisywane sa tylko bootloader, tablica partycji i program. Ustawienia (nvs)
# i czasy okrazen (littlefs) zostaja w plytce.
param([ValidateSet('', 'rssi', 'wifi')][string]$Plytka = '', [string]$Port = '')
$ErrorActionPreference = 'Stop'

$Root = Split-Path $PSScriptRoot
$Data = Join-Path $env:LOCALAPPDATA 'LabTimeOSD'
$Boards = @{
    rssi = @{ Name = 'ESP RSSI'; Dir = 'esp-rssi'; Files = [ordered]@{ '0x2000' = 'bootloader.bin'; '0x8000' = 'partitions.bin'; '0x10000' = 'firmware.bin' } }
    wifi = @{ Name = 'ESP WiFi'; Dir = 'esp-wifi'; Files = [ordered]@{ '0x2000' = 'bootloader.bin'; '0x8000' = 'partitions.bin'; '0xe000' = 'boot_app0.bin'; '0x10000' = 'firmware.bin' } }
}
# Oficjalny esptool firmy Espressif, pobierany raz, gdy nie ma go na komputerze.
$ToolUrl = 'https://github.com/espressif/esptool/releases/download/v5.1.0/esptool-v5.1.0-windows-amd64.zip'
$ToolSha = 'F68A8F7728ADFC59CD60F9424928199E76EAC66372C7BDC23898AA32753A437A'
$ToolDir = Join-Path $Data 'esptool-5.1.0'

function Find-Tool {
    $own = Get-ChildItem $ToolDir -Recurse -Filter esptool.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($own) { return $own.FullName }
    $pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\esptool.exe'
    if (Test-Path $pio) {
        # Wersje sprzed 5 maja inne nazwy polecen.
        try { if ((& $pio version | Out-String) -match '(?m)^v?([5-9]|\d\d)\.\d') { return $pio } } catch {}
    }
    return $null
}

function Install-Tool([scriptblock]$Wait) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    New-Item -ItemType Directory -Force $Data | Out-Null
    $zip = Join-Path $Data 'esptool.zip'
    $task = (New-Object Net.WebClient).DownloadFileTaskAsync($ToolUrl, $zip)
    while (-not $task.IsCompleted) { & $Wait }
    if ($task.IsFaulted) { throw 'Nie udało się pobrać esptool. Sprawdź internet (sieć LabTimer go nie ma).' }
    if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $ToolSha) {
        Remove-Item $zip
        throw 'Pobrany plik esptool jest uszkodzony. Spróbuj jeszcze raz.'
    }
    Expand-Archive $zip $ToolDir -Force
    Remove-Item $zip
    return Find-Tool
}

# Podlaczone plytki ESP32-C5: port i numer (MAC).
function Get-Boards {
    $found = @()
    foreach ($d in Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE 'USB\\VID[_]303A&PID[_]1001%'") {
        if ($d.Name -notmatch '\((COM\d+)\)') { continue }
        $com = $Matches[1]
        $id = $d.DeviceID
        if ($id -match '&MI_') {
            $id = (Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_Parent -ErrorAction SilentlyContinue).Data
        }
        $found += [pscustomobject]@{ Port = $com; Mac = ("$id" -split '\\')[-1] }
    }
    return $found
}

function Get-FlashArgs([string]$which, [string]$com) {
    $b = $Boards[$which]
    $a = @('--chip', 'esp32c5', '--port', $com, '--baud', '460800', '--before', 'default-reset', '--after', 'hard-reset',
        'write-flash', '-z', '--flash-mode', 'dio', '--flash-freq', '80m', '--flash-size', 'detect')
    foreach ($at in $b.Files.Keys) {
        $file = Join-Path $Root ('firmware\' + $b.Dir + '\' + $b.Files[$at])
        if (-not (Test-Path $file)) { throw "Brakuje pliku: $file" }
        $a += $at
        $a += ('"' + $file + '"')
    }
    return $a
}

# ---- bez okna ------------------------------------------------------------------
if ($Plytka) {
    if (-not $Port) { throw 'Podaj port, np. -Port COM3' }
    $tool = Find-Tool
    if (-not $tool) { Write-Host 'Pobieram esptool (60 MB)...'; $tool = Install-Tool { Start-Sleep -Milliseconds 200 } }
    $p = Start-Process $tool -ArgumentList (Get-FlashArgs $Plytka $Port) -NoNewWindow -PassThru
    $null = $p.Handle
    $p.WaitForExit()
    exit $p.ExitCode
}

# ---- okno ----------------------------------------------------------------------
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()

# Ktora plytka jest ktora: zapamietane po wgraniu, tylko na tym komputerze.
$RolesFile = Join-Path $Data 'plytki.json'
$Roles = @{}
try {
    $saved = Get-Content $RolesFile -Raw -Encoding UTF8 -ErrorAction Stop | ConvertFrom-Json
    foreach ($x in $saved.PSObject.Properties) { if ($Boards.ContainsKey([string]$x.Value)) { $Roles[$x.Name] = [string]$x.Value } }
} catch {}
function Save-Role([string]$mac, [string]$which) {
    if (-not $mac) { return }
    $Roles[$mac] = $which
    New-Item -ItemType Directory -Force $Data | Out-Null
    $Roles | ConvertTo-Json | Set-Content $RolesFile -Encoding UTF8
}

$form = New-Object Windows.Forms.Form -Property @{ Text = 'LabTimeOSD: wgrywanie'; StartPosition = 'CenterScreen'; AutoScaleMode = 'Dpi'
    FormBorderStyle = 'FixedSingle'; MaximizeBox = $false; ClientSize = '540,470'; Font = (New-Object Drawing.Font 'Segoe UI', 10) }
$info = New-Object Windows.Forms.Label -Property @{ Location = '16,14'; Size = '508,44'
    Text = "1. Podłącz płytkę kablem USB (z przesyłaniem danych).`n2. Naciśnij przycisk z jej nazwą." }
$list = New-Object Windows.Forms.ListBox -Property @{ Location = '16,66'; Size = '508,64'; IntegralHeight = $false; AccessibleName = 'Podłączone płytki' }
$bold = New-Object Drawing.Font 'Segoe UI', 12, ([Drawing.FontStyle]::Bold)
$bRssi = New-Object Windows.Forms.Button -Property @{ Location = '16,142'; Size = '248,58'; Text = 'Wgraj ESP RSSI'; Font = $bold; Enabled = $false }
$bWifi = New-Object Windows.Forms.Button -Property @{ Location = '276,142'; Size = '248,58'; Text = 'Wgraj ESP WiFi'; Font = $bold; Enabled = $false }
$hint = New-Object Windows.Forms.Label -Property @{ Location = '16,206'; Size = '508,40'; ForeColor = 'DimGray'
    Text = "RSSI: czujnik przy bramce. WiFi: sieć LabTimer i strona na telefon.`nZapisane czasy i kalibracja zostają w płytce." }
$state = New-Object Windows.Forms.Label -Property @{ Location = '16,254'; Size = '508,48'; Font = $bold }
$bar = New-Object Windows.Forms.ProgressBar -Property @{ Location = '16,306'; Size = '508,16' }
$log = New-Object Windows.Forms.TextBox -Property @{ Location = '16,332'; Size = '508,122'; Multiline = $true; ReadOnly = $true; ScrollBars = 'Vertical'
    Font = (New-Object Drawing.Font 'Consolas', 8.5); AccessibleName = 'Szczegóły' }
$form.Controls.AddRange(@($info, $list, $bRssi, $bWifi, $hint, $state, $bar, $log))

$script:found = @()
$script:seen = $null
$script:busy = $false
$script:done = $false

function Set-State([string]$text, [string]$color = 'Black') { $state.Text = $text; $state.ForeColor = $color }

function Update-Boards([bool]$force) {
    if ($script:busy) { return }
    $ports = ([IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique) -join ','
    if (-not $force -and $ports -eq $script:seen) { return }
    $script:seen = $ports
    $keep = if ($list.SelectedIndex -ge 0 -and $script:found.Count) { $script:found[$list.SelectedIndex].Port } else { '' }
    $script:found = @(Get-Boards)
    $list.Items.Clear()
    foreach ($b in $script:found) {
        $role = if ($Roles.ContainsKey($b.Mac)) { $Boards[$Roles[$b.Mac]].Name } else { 'nieznana płytka' }
        $i = $list.Items.Add("$($b.Port)   $role   ($($b.Mac))")
        if ($b.Port -eq $keep) { $list.SelectedIndex = $i }
    }
    $n = $script:found.Count
    if ($n -eq 1) { $list.SelectedIndex = 0 }
    $bRssi.Enabled = $bWifi.Enabled = $n -gt 0
    if ($script:done -and $n) { return }   # wynik ostatniego wgrywania zostaje na ekranie
    $script:done = $false
    if (-not $n) {
        $list.Items.Add('Nie widzę płytki. Zmień kabel albo podłącz ją z wciśniętym przyciskiem B.') | Out-Null
        Set-State 'Czekam na płytkę'
    } elseif ($n -eq 1) { Set-State 'Płytka podłączona' }
    else { Set-State 'Widzę kilka płytek. Zaznacz jedną na liście.' }
}

function Start-Flash([string]$which) {
    if ($script:busy) { return }
    $i = $list.SelectedIndex
    if ($i -lt 0 -or $i -ge $script:found.Count) { Set-State 'Najpierw zaznacz płytkę na liście.' 'Firebrick'; return }
    $b = $script:found[$i]
    $name = $Boards[$which].Name
    if ($Roles.ContainsKey($b.Mac) -and $Roles[$b.Mac] -ne $which) {
        $q = "Ta płytka to $($Boards[$Roles[$b.Mac]].Name), a wgrywasz program $name.`n`nZamienić jej rolę?"
        if ([Windows.Forms.MessageBox]::Show($form, $q, 'Inna płytka', 'YesNo', 'Warning', 'Button2') -ne 'Yes') { return }
    }
    $script:busy = $true
    $bRssi.Enabled = $bWifi.Enabled = $list.Enabled = $false
    $log.Text = ''
    $bar.Style = 'Marquee'
    $pump = { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 40 }
    $out = Join-Path $env:TEMP 'labtimeosd-wgraj.txt'
    try {
        $flash = Get-FlashArgs $which $b.Port
        $tool = Find-Tool
        if (-not $tool) {
            Set-State 'Pierwszy raz: pobieram esptool (60 MB)…'
            $tool = Install-Tool $pump
        }
        Set-State "Wgrywam $name. Nie odłączaj kabla."
        $p = Start-Process $tool -ArgumentList $flash -WindowStyle Hidden -PassThru -RedirectStandardOutput $out -RedirectStandardError "$out.err"
        $null = $p.Handle   # bez tego ExitCode bywa pusty
        while (-not $p.HasExited) { & $pump }
        $p.WaitForExit()
        $text = ((Get-Content $out, "$out.err" -Encoding UTF8 -ErrorAction SilentlyContinue) |
            Where-Object { $_ -and $_ -notmatch '\d+(\.\d+)?%' }) -join "`r`n"
        $log.Text = $text
        if ($p.ExitCode -eq 0) {
            Save-Role $b.Mac $which
            Set-State "Gotowe! $name ma nowy program." 'DarkGreen'
        } elseif ($text -match 'busy|PermissionError|Access is denied|Odmowa') {
            Set-State 'Port jest zajęty. Zamknij inne programy, które używają płytki, i spróbuj ponownie.' 'Firebrick'
        } elseif ($text -match 'not ESP32|This chip is') {
            Set-State 'To nie jest ESP32-C5.' 'Firebrick'
        } else {
            Set-State 'Nie udało się. Podłącz płytkę z wciśniętym przyciskiem B i spróbuj ponownie.' 'Firebrick'
        }
    } catch {
        Set-State $_.Exception.Message 'Firebrick'
    } finally {
        $log.SelectionStart = $log.TextLength
        $log.ScrollToCaret()
        $bar.Style = 'Blocks'
        $bar.Value = 0
        $list.Enabled = $true
        $script:busy = $false
        $script:done = $true
        Update-Boards $true
    }
}

$bRssi.Add_Click({ Start-Flash 'rssi' })
$bWifi.Add_Click({ Start-Flash 'wifi' })
$form.Add_FormClosing({ param($s, $e) if ($script:busy) { $e.Cancel = $true; Set-State 'Poczekaj, aż wgrywanie się skończy.' 'Firebrick' } })
$timer = New-Object Windows.Forms.Timer -Property @{ Interval = 1000 }
$timer.Add_Tick({ Update-Boards $false })
$form.Add_Shown({ Update-Boards $true; $timer.Start() })
[void]$form.ShowDialog()
