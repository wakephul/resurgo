# il programma per windows: fa posto a resurgo accanto a windows e lo aggiunge al menu di avvio.
# da windows 7 sp1 (powershell 2.0, .net 2.0) a windows 11: niente cmdlet ne' metodi piu' nuovi.
# lo lancia "Installa Resurgo.cmd", come amministratore. i file di resurgo stanno nella stessa cartella
# (li prepara build/pacchetto-windows.sh). il registro di quello che fa va in %TEMP%\resurgo-installa.txt
# RESURGO_PROVA=installa:GB, installa:GB:riavvia o togli fa tutto da solo e senza domande, scrivendo
# "MISURA ..." su COM1 (le prove in qemu, build/prova-windows.sh). RESURGO_GUASTO=voce fa fallire la voce di
# avvio dopo aver ristretto C:, per provare che si torna indietro

$qui = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $qui 'pulisci.ps1')
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$GB = [int64]1073741824
$C = $env:SystemDrive
$dest = "$C\Resurgo"
$dati = Join-Path $env:ProgramData 'Resurgo'
$registro = Join-Path $env:TEMP 'resurgo-installa.txt'
$prova = "$env:RESURGO_PROVA"
$com = $null
if ($prova) { try { $com = New-Object System.IO.Ports.SerialPort 'COM1', 115200; $com.Open() } catch { $com = $null } }

function Scrivi([string]$t) {
	Add-Content -Path $registro -Value ((Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' ' + $t)
	if ($com) { $com.WriteLine("MISURA windows $t") }
}
function Foto([string]$nome) {
	if (-not $com) { return }
	$finestra.Refresh(); [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 500
	$com.WriteLine("MISURA scatta programma-$nome"); Start-Sleep -Seconds 3
}
function Aspetta { [System.Windows.Forms.Application]::DoEvents() }

# lancia un programma e ne torna l'uscita; intanto la finestra resta viva. il codice d'uscita va in $script:uscita
# una cartella che solo SYSTEM e gli amministratori possono scrivere (gli utenti solo leggere). C:\ e
# ProgramData lasciano scrivere gli utenti nelle sottocartelle, e qui dentro c'e' uno script che gira come
# SYSTEM. se la cartella c'e' gia' non la uso: potrebbe averla preparata qualcun altro. SID e non nomi,
# perche' su Windows in italiano i gruppi si chiamano diversamente
function CartellaProtetta([string]$p) {
	if (Test-Path -LiteralPath $p) { throw "La cartella $p c'è già. Premi Togli Resurgo, poi riprova." }
	New-Item -ItemType Directory -Path $p -Force | Out-Null
	[void](Esegui (Strumento icacls) "`"$p`" /inheritance:r /grant:r *S-1-5-18:(OI)(CI)F *S-1-5-32-544:(OI)(CI)F *S-1-5-32-545:(OI)(CI)RX")
	if ($script:uscita -ne 0) { throw "Non riesco a proteggere la cartella $p." }
}

function Esegui([string]$exe, [string]$argomenti) {
	$f = [System.IO.Path]::GetTempFileName()
	$p = Start-Process -FilePath $env:ComSpec -ArgumentList "/c `"`"$exe`" $argomenti > `"$f`" 2>&1`"" -WindowStyle Hidden -PassThru
	$null = $p.Handle
	while (-not $p.HasExited) { Aspetta; Start-Sleep -Milliseconds 100 }
	$script:uscita = $p.ExitCode
	$t = [System.IO.File]::ReadAllText($f, [System.Text.Encoding]::Default)
	Remove-Item $f -Force -ErrorAction SilentlyContinue
	Scrivi ("$([System.IO.Path]::GetFileName($exe)) $argomenti -> $script:uscita")
	return $t
}
function Diskpart([string]$comandi) {
	$f = [System.IO.Path]::GetTempFileName()
	[System.IO.File]::WriteAllText($f, $comandi, [System.Text.Encoding]::ASCII)
	$t = Esegui (Strumento diskpart) "/s `"$f`""
	Remove-Item $f -Force -ErrorAction SilentlyContinue
	return $t
}
function InGB([int64]$b) {
	$g = $b / $GB
	if ($g -lt 10) { return ('{0:0.0} GB' -f $g) }
	return ('{0:0} GB' -f [math]::Floor($g))
}
function Chiedi([string]$testo) {
	Scrivi "domanda: $testo"
	if ($prova) { return $true }
	return ([System.Windows.Forms.MessageBox]::Show($finestra, $testo, 'Resurgo', 'YesNo', 'Question') -eq 'Yes')
}
function Avvisa([string]$testo, [string]$icona) {
	Scrivi "avviso: $testo"
	if ($prova) { return }
	[void][System.Windows.Forms.MessageBox]::Show($finestra, $testo, 'Resurgo', 'OK', $icona)
}

# i file di resurgo accanto al programma
$x64 = $true
if (Test-Path "$qui\versione.txt") { $x64 = -not ((Get-Content "$qui\versione.txt") -contains 'arch=x86') }
$FILE_EFI = 'grubx64.efi'; if (-not $x64) { $FILE_EFI = 'grubia32.efi' }
$FILE = @('sistema.img', 'avvio.img', 'grub.cfg', 'resurgo.ldr', $FILE_EFI)
$ESP_EFI = '\EFI\Resurgo\dawindows.efi'

# --- i controlli. $s tiene tutto quello che serve alla finestra e all'installazione
function Controlla {
	$s = @{}
	$s.problemi = @()
	$s.admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
	if (-not $s.admin) { $s.problemi += 'Il programma non ha i permessi di amministratore. Chiudilo e avvialo da "Installa Resurgo.cmd".' }
	$s.installato = Test-Path "$dest\scelte.json"

	$mancano = @($FILE | Where-Object { -not (Test-Path (Join-Path $qui $_)) })
	$s.file = [int64]0
	foreach ($f in $FILE) { if (Test-Path (Join-Path $qui $f)) { $s.file += (Get-Item (Join-Path $qui $f)).Length } }
	if ($mancano.Count -gt 0 -and -not $s.installato) { $s.problemi += "Mancano dei file di Resurgo accanto al programma: $($mancano -join ', '). Scarica di nuovo la cartella intera." }

	# processore: resurgo x86_64 vuole un processore a 64 bit, anche sotto un windows a 32 bit
	$cpu = @(Get-WmiObject Win32_Processor)[0]
	if ($x64 -and $cpu.DataWidth -ne 64) { $s.problemi += 'Questo Resurgo è per processori a 64 bit, e questo PC ha un processore a 32 bit. Scarica la versione per 32 bit.' }

	# bios o uefi: windows 8 e successivi lo dicono in firmware_type, su windows 7 lo dice il caricatore di windows
	if ($env:firmware_type) { $s.uefi = ($env:firmware_type -eq 'UEFI') }
	else { $s.uefi = ((Esegui (Strumento bcdedit) '/enum {current}') -match 'winload\.efi') }
	$s.secureboot = $false
	if ($s.uefi) {
		$sb = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\SecureBoot\State' -ErrorAction SilentlyContinue
		$s.secureboot = ($sb -and $sb.UEFISecureBootEnabled -eq 1)
		if ($s.secureboot) { $s.problemi += 'Secure Boot è attivo e Resurgo non può partire. Spegnilo nelle impostazioni del firmware (UEFI) del PC, poi riapri il programma.' }
	}

	# bitlocker: con wmi (anche la cifratura del dispositivo di windows 11 home), altrimenti manage-bde
	$s.cifrato = $false
	try {
		$v = Get-WmiObject -Namespace 'root\cimv2\Security\MicrosoftVolumeEncryption' -Class Win32_EncryptableVolume -Filter "DriveLetter='$C'" -ErrorAction Stop
		if ($v) { $s.cifrato = ($v.ProtectionStatus -ne 0) -or ($v.GetConversionStatus().ConversionStatus -ne 0) }
	} catch {
		$mb = Strumento manage-bde
		if (Test-Path $mb) {
			$t = Esegui $mb "-status $C"
			if ($t -match '(\d+)[,.]?\d*\s?%') { $s.cifrato = ([int]$matches[1] -gt 0) }
		}
	}
	if ($s.cifrato) { $s.problemi += "C: è cifrato con BitLocker: Resurgo non può leggerlo. Per usare questo programma va tolta la cifratura (Pannello di controllo, Crittografia unità BitLocker, Disattiva BitLocker)." }

	# ibernazione e avvio rapido: col disco "ibernato" resurgo non puo' scrivere su C:
	$p = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Power' -ErrorAction SilentlyContinue
	$s.ibernazione = ($p -and $p.HibernateEnabled -eq 1) -or (Test-Path "$C\hiberfil.sys")

	# lo spazio: quanto usa windows, quanto gli resta di margine, quanto si puo' davvero restringere
	$d = Get-WmiObject Win32_LogicalDisk -Filter "DeviceID='$C'"
	$s.totale = [int64]$d.Size
	$s.usati = [int64]$d.Size - [int64]$d.FreeSpace
	if (-not $s.installato) { $s.usati += $s.file }
	$s.margine = [int64][math]::Max(10 * $GB, 0.15 * $s.usati)
	$s.perregola = $s.totale - $s.usati - $s.margine
	$t = Diskpart "select volume $($C.Substring(0,1))`r`nshrink querymax`r`n"
	$s.restringibile = [int64]0
	if ($t -match '\((\d+)\s*MB\)') { $s.restringibile = [int64]$matches[1] * 1048576 }
	elseif ($t -match '(\d+)\s*MB') { $s.restringibile = [int64]$matches[1] * 1048576 }
	if (-not $s.installato) { $s.restringibile -= $s.file }
	$s.massimo = [int][math]::Floor([math]::Min($s.perregola, $s.restringibile) / $GB)
	if ($s.massimo -lt 0) { $s.massimo = 0 }

	# il disco di C: e le sue partizioni: su mbr ne servono una libera (al massimo quattro primarie)
	$part = @(Get-WmiObject -Query "ASSOCIATORS OF {Win32_LogicalDisk.DeviceID='$C'} WHERE AssocClass=Win32_LogicalDiskToPartition")[0]
	$s.disco = $part.DiskIndex
	$tutte = @(Get-WmiObject Win32_DiskPartition -Filter "DiskIndex=$($s.disco)")
	$s.gpt = @($tutte | Where-Object { $_.Type -like 'GPT*' }).Count -gt 0
	$s.primarie = @($tutte | Where-Object { $_.PrimaryPartition }).Count
	if (-not $s.gpt -and $s.primarie -ge 4) { $s.problemi += 'Il disco ha già quattro partizioni, il massimo per i dischi di questo tipo (MBR): non c''è posto per quelle di Resurgo.' }

	if (-not $s.installato -and $s.massimo -lt 5) {
		if ($s.perregola -lt 5 * $GB) {
			$s.problemi += "Windows usa $(InGB $s.usati) e gli servono altri $(InGB $s.margine) di margine: per Resurgo restano meno dei 5 GB che servono. Libera spazio su C: (svuota il cestino, togli i programmi che non usi) e riprova."
		} else {
			$s.problemi += "Windows riesce a liberare solo $(InGB $s.restringibile): alcuni suoi file stanno in fondo al disco e non si spostano. Riavvia il PC, ottimizza C: (Esplora file, clic destro su C:, Proprietà, Strumenti, Ottimizza) e riprova."
		}
	}
	Scrivi ("controlli: uefi=$($s.uefi) cifrato=$($s.cifrato) ibernazione=$($s.ibernazione) totale=$($s.totale) usati=$($s.usati) " +
		"margine=$($s.margine) restringibile=$($s.restringibile) massimo=$($s.massimo)GB gpt=$($s.gpt) primarie=$($s.primarie) installato=$($s.installato)")
	return $s
}

# --- la finestra
$carattere = New-Object System.Drawing.Font('Segoe UI', 10)
$grassetto = New-Object System.Drawing.Font('Segoe UI', 10, [System.Drawing.FontStyle]::Bold)
$rosso = [System.Drawing.Color]::FromArgb(196, 49, 27)
$cenere = [System.Drawing.Color]::FromArgb(94, 94, 94)
$linea = [System.Drawing.Color]::FromArgb(220, 220, 220)
$verde = [System.Drawing.Color]::FromArgb(30, 120, 50)

$finestra = New-Object System.Windows.Forms.Form
$finestra.Text = 'Resurgo accanto a Windows'
$finestra.ClientSize = New-Object System.Drawing.Size(640, 640)
$finestra.FormBorderStyle = 'FixedDialog'
$finestra.MaximizeBox = $false
$finestra.StartPosition = 'CenterScreen'
$finestra.Font = $carattere
$finestra.BackColor = [System.Drawing.Color]::White
if (Test-Path "$qui\resurgo.ico") { $finestra.Icon = New-Object System.Drawing.Icon("$qui\resurgo.ico") }

function Etichetta($testo, $x, $y, $l, $a, $genitore) {
	$e = New-Object System.Windows.Forms.Label
	$e.Text = $testo; $e.Location = New-Object System.Drawing.Point($x, $y); $e.Size = New-Object System.Drawing.Size($l, $a)
	$genitore.Controls.Add($e)
	return $e
}
function Gruppo($testo, $y, $a) {
	$g = New-Object System.Windows.Forms.GroupBox
	$g.Text = $testo; $g.Font = $grassetto
	$g.Location = New-Object System.Drawing.Point(16, $y); $g.Size = New-Object System.Drawing.Size(608, $a)
	$finestra.Controls.Add($g)
	return $g
}

$titolo = Etichetta 'Resurgo accanto a Windows' 16 12 608 30 $finestra
$titolo.Font = New-Object System.Drawing.Font('Segoe UI', 15, [System.Drawing.FontStyle]::Bold)
$intro = Etichetta ("Questo programma fa posto a Resurgo sul disco C:. I tuoi file restano dove sono. " +
	"Poi, ogni volta che accendi il PC, potrai scegliere tra Windows e Resurgo.") 16 46 608 40 $finestra

# 1. controlli: una riga per controllo, nome a sinistra e risultato a destra
$g1 = Gruppo '1. Controlli' 92 168
$righe = @{}
$y = 26
foreach ($r in @(@('admin', 'Permessi'), @('avvio', 'Avvio del PC'), @('cifratura', 'Cifratura BitLocker'), @('ibernazione', 'Ibernazione'), @('disco', 'Disco C:'))) {
	$n = Etichetta $r[1] 12 $y 170 22 $g1; $n.Font = $carattere
	$v = Etichetta 'controllo...' 186 $y 410 22 $g1; $v.Font = $carattere
	$righe[$r[0]] = $v
	$y += 27
}
$righe['ibernazione'].Size = New-Object System.Drawing.Size(290, 22)
$spegni = New-Object System.Windows.Forms.Button
$spegni.Text = 'Spegnila'; $spegni.Font = $carattere
$spegni.Location = New-Object System.Drawing.Point(484, 103); $spegni.Size = New-Object System.Drawing.Size(110, 28)
$spegni.Visible = $false
$g1.Controls.Add($spegni)
$problemi = Etichetta '' 16 264 608 0 $finestra
$problemi.ForeColor = $rosso

# 2. lo spazio: cursore, barra del disco e numeri
$g2 = Gruppo '2. Quanto spazio dare a Resurgo' 272 196
$cursore = New-Object System.Windows.Forms.TrackBar
$cursore.Location = New-Object System.Drawing.Point(8, 24); $cursore.Size = New-Object System.Drawing.Size(592, 40)
$cursore.Minimum = 5; $cursore.Maximum = 5; $cursore.TickStyle = 'None'; $cursore.Enabled = $false
$g2.Controls.Add($cursore)
$barra = New-Object System.Windows.Forms.Panel
$barra.Location = New-Object System.Drawing.Point(16, 66); $barra.Size = New-Object System.Drawing.Size(576, 30)
$barra.BackColor = $linea
$g2.Controls.Add($barra)
$numeri = Etichetta '' 16 102 576 44 $g2; $numeri.Font = $carattere
$nota = Etichetta 'Resurgo vuole almeno 5 GB, meglio 20 o più. A Windows resta lo spazio che usa più un margine per lavorare (almeno 10 GB).' 16 146 576 40 $g2
$nota.Font = $carattere; $nota.ForeColor = $cenere

$documenti = New-Object System.Windows.Forms.CheckBox
$documenti.Text = 'Porta in Resurgo anche i miei documenti (Desktop, Documenti, Immagini, Musica, Video)'
$documenti.Location = New-Object System.Drawing.Point(20, 474); $documenti.Size = New-Object System.Drawing.Size(600, 24)
$documenti.Checked = $true
$finestra.Controls.Add($documenti)

# 3. l'installazione: il passo in corso e una barra di avanzamento
$g3 = Gruppo '3. Installazione' 504 82
$stato = Etichetta 'Quando sei pronto, premi Installa.' 12 24 584 22 $g3; $stato.Font = $carattere
$avanzamento = New-Object System.Windows.Forms.ProgressBar
$avanzamento.Location = New-Object System.Drawing.Point(12, 50); $avanzamento.Size = New-Object System.Drawing.Size(584, 18)
$g3.Controls.Add($avanzamento)

function Pulsante($testo, $x) {
	$b = New-Object System.Windows.Forms.Button
	$b.Text = $testo; $b.Location = New-Object System.Drawing.Point($x, 598); $b.Size = New-Object System.Drawing.Size(140, 32)
	$finestra.Controls.Add($b)
	return $b
}
$togli = Pulsante 'Togli Resurgo' 16
$installa = Pulsante 'Installa' 330
$chiudi = Pulsante 'Chiudi' 484
$installa.Font = $grassetto
$installa.Enabled = $false; $togli.Enabled = $false
$finestra.AcceptButton = $installa

$s = $null
function Riga([string]$nome, [string]$testo, [bool]$ok) {
	$righe[$nome].Text = $testo
	if ($ok) { $righe[$nome].ForeColor = $verde } else { $righe[$nome].ForeColor = $rosso }
}

# la barra: windows usato (grigio scuro), windows libero (grigio chiaro), resurgo (rosso)
$barra.Add_Paint({
	param($o, $e)
	if (-not $s -or $s.totale -le 0) { return }
	$l = $barra.Width; $a = $barra.Height
	$r = [int64]$cursore.Value * $GB
	if ($s.installato) { $r = 0 }
	$xu = [int]($l * $s.usati / $s.totale)
	$xr = [int]($l * ($s.totale - $r) / $s.totale)
	$e.Graphics.FillRectangle((New-Object System.Drawing.SolidBrush($cenere)), 0, 0, $xu, $a)
	$e.Graphics.FillRectangle((New-Object System.Drawing.SolidBrush($rosso)), $xr, 0, $l - $xr, $a)
})

function Aggiorna {
	if (-not $s) { return }
	$r = [int64]$cursore.Value * $GB
	if ($s.installato) {
		$numeri.Text = 'Resurgo è già pronto in C:\Resurgo. Al prossimo avvio del PC sceglilo nel menu.'
	} elseif ($s.massimo -lt 5) {
		$numeri.Text = "Disco C: da $(InGB $s.totale), Windows ne usa $(InGB $s.usati). Non c'è abbastanza spazio per Resurgo."
	} else {
		$numeri.Text = "Resurgo: $($cursore.Value) GB (puoi arrivare a $($s.massimo) GB)`r`n" +
			"Windows: da $(InGB $s.totale) passa a $(InGB ($s.totale - $r)), ne usa $(InGB $s.usati) e gliene restano liberi $(InGB ($s.totale - $r - $s.usati))"
	}
	$barra.Invalidate()
}
$cursore.Add_ValueChanged({ Aggiorna })

function MostraControlli {
	$stato.Text = 'Controllo il PC. Ci vuole qualche secondo...'
	$finestra.Refresh()
	$script:s = Controlla
	Riga 'admin' ($(if ($s.admin) { 'ok' } else { 'mancano: avvia il programma da "Installa Resurgo.cmd"' })) $s.admin
	if ($s.uefi) { $t = 'UEFI' } else { $t = 'BIOS' }
	if ($s.gpt) { $t += ', disco GPT' } else { $t += ', disco MBR' }
	if ($s.secureboot) { Riga 'avvio' "$t, Secure Boot attivo: va spento" $false } else { Riga 'avvio' $t $true }
	if ($s.cifrato) { Riga 'cifratura' 'attiva: va tolta' $false } else { Riga 'cifratura' 'spenta' $true }
	if ($s.ibernazione) { Riga 'ibernazione' 'attiva: va spenta' $false } else { Riga 'ibernazione' 'spenta' $true }
	$spegni.Visible = $s.ibernazione
	Riga 'disco' "$(InGB $s.totale), Windows ne usa $(InGB $s.usati)" ($s.massimo -ge 5 -or $s.installato)
	# i problemi, uno per riga, spostano in giu' il resto della finestra
	$problemi.Text = ($s.problemi -join "`r`n`r`n")
	$h = 0
	if ($s.problemi.Count -gt 0) { $h = [System.Windows.Forms.TextRenderer]::MeasureText($problemi.Text, $carattere, (New-Object System.Drawing.Size(608, 1000)), 'WordBreak').Height + 8 }
	$problemi.Size = New-Object System.Drawing.Size(608, $h)
	foreach ($o in @($g2, $documenti, $g3, $togli, $installa, $chiudi)) { $o.Top = $o.Tag + $h }
	# sugli schermi bassi (i netbook da 600 righe) la finestra scorre
	$alta = 640 + $h
	$schermo = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea.Height - 40
	if ($alta -gt $schermo) { $finestra.AutoScroll = $true; $alta = $schermo }
	$finestra.ClientSize = New-Object System.Drawing.Size(640, $alta)
	if ($s.massimo -ge 5) {
		$cursore.Maximum = $s.massimo
		$cursore.Value = [math]::Min($s.massimo, [math]::Max(20, [math]::Floor($s.massimo / 2)))
		$cursore.LargeChange = [math]::Max(1, [math]::Floor($s.massimo / 10))
		$cursore.Enabled = -not $s.installato
	}
	$installa.Enabled = ($s.problemi.Count -eq 0) -and -not $s.installato
	$togli.Enabled = $s.installato -or (Test-Path $dest) -or (Test-Path "$dati\voce.txt")
	if ($s.installato) { $stato.Text = 'Resurgo è già pronto. Riavvia il PC e scegli Resurgo nel menu.' }
	elseif ($installa.Enabled) { $stato.Text = 'Quando sei pronto, premi Installa.' }
	else { $stato.Text = 'Prima va sistemato quello che è scritto in rosso.' }
	Aggiorna
}
foreach ($o in @($g2, $documenti, $g3, $togli, $installa, $chiudi)) { $o.Tag = $o.Top }

function SpegniIbernazione {
	if (-not (Chiedi ("Windows è ibernato o ha l'avvio rapido attivo: quando si spegne, il disco C: resta 'in sospeso' e Resurgo non può scriverci.`r`n`r`n" +
		"Spengo l'ibernazione e l'avvio rapido? Windows ci metterà qualche secondo in più ad accendersi, nient'altro cambia."))) { return $false }
	[void](Esegui (Strumento powercfg) '/h off')
	if ($script:uscita -ne 0) { Avvisa 'Windows non è riuscito a spegnere l''ibernazione.' 'Error'; return $false }
	return $true
}
$spegni.Add_Click({ if (SpegniIbernazione) { MostraControlli } })

function Passo([string]$testo, [int]$percento) {
	$stato.Text = $testo; $avanzamento.Value = $percento
	Scrivi "passo: $testo"
	$finestra.Refresh()
}

# copia un file grande a pezzi, con la barra che avanza da $da a $a per cento
function Copia([string]$sorgente, [string]$meta, [int]$da, [int]$a) {
	$in = [System.IO.File]::OpenRead($sorgente)
	try {
		$out = [System.IO.File]::Create($meta)
		try {
			$buf = New-Object byte[] 4194304
			$tot = $in.Length; $fatti = [int64]0
			while (($n = $in.Read($buf, 0, $buf.Length)) -gt 0) {
				$out.Write($buf, 0, $n); $fatti += $n
				if ($tot -gt 0) { $avanzamento.Value = $da + [int](($a - $da) * $fatti / $tot) }
				Aspetta
			}
		} finally { $out.Close() }
	} finally { $in.Close() }
	if ((Get-Item $meta).Length -ne (Get-Item $sorgente).Length) { throw "La copia di $sorgente non è completa." }
}

function Json([string]$t) { return '"' + $t.Replace('\', '\\').Replace('"', '\"') + '"' }

function Installa {
	$quanti = [int]$cursore.Value
	if ($s.ibernazione -and -not (SpegniIbernazione)) { return }
	$dopo = $s.totale - $quanti * $GB
	if (-not (Chiedi ("Resurgo prende $quanti GB. C: passa da $(InGB $s.totale) a $(InGB $dopo).`r`n`r`n" +
		"I tuoi file restano dove sono. Ci vuole qualche minuto. Comincio?"))) { return }
	$installa.Enabled = $false; $togli.Enabled = $false; $chiudi.Enabled = $false; $cursore.Enabled = $false; $spegni.Enabled = $false
	$fatto = @{}
	try {
		Passo "Copio i file di Resurgo in $dest..." 0
		CartellaProtetta $dest
		$fatto.cartella = $true
		$i = 0
		foreach ($f in $FILE) {
			Copia (Join-Path $qui $f) (Join-Path $dest $f) ([int](50 * $i / $FILE.Count)) ([int](50 * ($i + 1) / $FILE.Count))
			$i++
		}
		# sistema.img e' gran parte della copia: la barra conta i file, non i byte. va bene lo stesso

		Passo "Restringo C: di $quanti GB. Può volerci qualche minuto..." 50
		$prima = [int64](Get-WmiObject Win32_LogicalDisk -Filter "DeviceID='$C'").Size
		$mb = $quanti * 1024
		$t = Diskpart "select volume $($C.Substring(0,1))`r`nshrink desired=$mb minimum=$mb`r`n"
		Scrivi ($t -replace "`r?`n", ' | ')
		$ora = [int64](Get-WmiObject Win32_LogicalDisk -Filter "DeviceID='$C'").Size
		if ($ora -gt $prima - $quanti * $GB + 64MB) { throw "Windows non è riuscito a restringere C: (è ancora di $(InGB $ora))." }
		$fatto.ristretto = $mb
		if ($prova -and $env:RESURGO_GUASTO -eq 'voce') { throw 'Guasto di prova: la voce di avvio non si aggiunge.' }

		Passo 'Aggiungo Resurgo al menu di avvio...' 80
		$bcd = Strumento bcdedit
		$efi = ''
		if ($s.uefi) {
			# grub nella partizione efi, e una voce del firmware che lo avvia, prima di windows: il menu di grub
			# propone windows (predefinito) e resurgo
			$esp = MontaEsp
			if (-not $esp) { throw 'Non trovo la partizione di avvio EFI.' }
			try {
				New-Item -ItemType Directory -Path "$esp\EFI\Resurgo" -Force | Out-Null
				Copy-Item (Join-Path $qui $FILE_EFI) "$esp$ESP_EFI" -Force
				$efi = $ESP_EFI; $fatto.efi = $true
			} finally { SmontaEsp $esp }
			$t = Esegui $bcd '/copy {bootmgr} /d "Resurgo"'
		} else {
			# il menu di windows carica grub come un settore di avvio (lnxboot.img + core.img)
			$t = Esegui $bcd '/create /d "Resurgo" /application bootsector'
		}
		if ($t -notmatch '\{[0-9a-fA-F-]{36}\}') { throw "Windows non ha creato la voce di avvio: $t" }
		$voce = $matches[0]
		$fatto.voce = $voce
		# voce.txt subito: se qualcosa va male da qui in poi, pulisci.ps1 sa cosa togliere
		CartellaProtetta $dati
		[System.IO.File]::WriteAllText("$dati\voce.txt", "voce=$voce`r`nefi=$efi`r`n")
		if ($s.uefi) {
			$cmd = @("/set $voce path $ESP_EFI", "/set {fwbootmgr} displayorder $voce /addfirst")
		} else {
			$cmd = @("/set $voce device partition=$C", "/set $voce path \Resurgo\resurgo.ldr", "/displayorder $voce /addlast")
		}
		foreach ($a in $cmd) {
			$t = Esegui $bcd $a
			if ($script:uscita -ne 0) { throw "bcdedit $a non è riuscito: $t" }
		}

		Passo 'Scrivo le scelte fatte...' 95
		$j = "{`n" +
			"  `"versione`": 1,`n" +
			"  `"firmware`": `"$(if ($s.uefi) { 'uefi' } else { 'bios' })`",`n" +
			"  `"tabella`": `"$(if ($s.gpt) { 'gpt' } else { 'dos' })`",`n" +
			"  `"disco_windows`": $($s.disco),`n" +
			"  `"resurgo_byte`": $($quanti * $GB),`n" +
			"  `"windows_byte_prima`": $prima,`n" +
			"  `"windows_byte_dopo`": $ora,`n" +
			"  `"documenti`": $(if ($documenti.Checked) { 'true' } else { 'false' }),`n" +
			"  `"voce_avvio`": $(Json $voce),`n" +
			"  `"file_efi`": $(Json $efi),`n" +
			"  `"data`": `"$(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss')`"`n}`n"
		[System.IO.File]::WriteAllText("$dest\scelte.json", $j, (New-Object System.Text.UTF8Encoding $false))
		# pulizia automatica: a ogni avvio di windows, se C:\Resurgo non c'e' piu', toglie la voce di avvio
		Copy-Item (Join-Path $qui 'pulisci.ps1') "$dati\pulisci.ps1" -Force
		[void](Esegui (Strumento schtasks) "/create /tn Resurgo /sc onstart /ru SYSTEM /tr `"powershell -NoProfile -ExecutionPolicy Bypass -File $dati\pulisci.ps1`" /f")

		Passo 'Fatto. Resurgo è pronto: riavvia il PC e scegli Resurgo nel menu.' 100
		$s.installato = $true
		Aggiorna
		$chiudi.Enabled = $true; $togli.Enabled = $true
		$riavvia = $prova -like '*:riavvia'
		if (-not $prova) {
			$riavvia = Chiedi ("Resurgo è pronto.`r`n`r`nQuando il PC si riaccende compare un menu: scegli Resurgo con le frecce e premi Invio. " +
				"Se non scegli niente, parte Windows come sempre.`r`n`r`nRiavvio adesso?")
		}
		Foto 'fatto'
		if ($riavvia) { Scrivi 'riavvio'; [void](Esegui (Strumento shutdown) '/r /t 0') }
	} catch {
		$errore = $_.Exception.Message
		Scrivi "errore: $errore"
		Passo 'Qualcosa non è andato: rimetto le cose come prima...' $avanzamento.Value
		$resta = ''
		if ($fatto.ristretto) {
			# lo spazio appena liberato sta subito dopo C:, e lo si ridà a windows
			[void](Diskpart "select volume $($C.Substring(0,1))`r`nextend size=$($fatto.ristretto)`r`n")
			if ($script:uscita -ne 0) { $resta += "`r`nLo spazio liberato ($($fatto.ristretto / 1024) GB) è rimasto libero: per ridarlo a Windows apri Gestione disco, clic destro su C:, Estendi volume." }
		}
		if ((TogliResurgo) -ne 0) { $resta += "`r`nNon sono riuscito a togliere tutto: riprova con Togli Resurgo." }
		Passo 'Non installato: tutto è come prima.' 0
		Avvisa ("Resurgo non è stato installato.`r`n`r`n$errore`r`n`r`nHo rimesso le cose come prima.$resta`r`n`r`nIl registro di quello che è successo è in $registro") 'Error'
		MostraControlli
	}
	$chiudi.Enabled = $true
}

function Togli {
	if (-not (Chiedi ("Tolgo Resurgo: la voce nel menu di avvio e la cartella $dest.`r`n`r`n" +
		"Lo spazio che avevi dato a Resurgo resta libero. Continuo?"))) { return }
	Passo 'Tolgo Resurgo...' 50
	$errori = TogliResurgo
	if ($errori -eq 0) {
		Passo 'Resurgo è stato tolto.' 100
		Avvisa ("Fatto: Resurgo non c'è più nel menu di avvio e la cartella $dest è stata cancellata.`r`n`r`n" +
			"Lo spazio che gli avevi dato resta libero. Per ridarlo a Windows: clic destro su Start, Gestione disco, clic destro su C:, Estendi volume.") 'Information'
	} else {
		Passo 'Non sono riuscito a togliere tutto.' 0
		Avvisa "Non sono riuscito a togliere tutto. Riavvia il PC e riprova. Il registro è in $registro" 'Warning'
	}
	Foto 'tolto'
	MostraControlli
}

$installa.Add_Click({ Installa })
$togli.Add_Click({ Togli })
$chiudi.Add_Click({ $finestra.Close() })

# all'apertura: i controlli, poi (nelle prove) quello che chiede RESURGO_PROVA
$avvio = New-Object System.Windows.Forms.Timer
$avvio.Interval = 300
$avvio.Add_Tick({
	$avvio.Stop()
	Scrivi "avvio: $([Environment]::OSVersion.VersionString), powershell $($PSVersionTable.PSVersion)"
	MostraControlli
	if (-not $prova) { return }
	Foto 'controlli'
	if ($prova -match '^installa:(\d+)') {
		if ($s.massimo -ge 5) { $cursore.Value = [math]::Max(5, [math]::Min($s.massimo, [int]$matches[1])) }
		Aggiorna
		Foto 'spazio'
		Installa
	} elseif ($prova -eq 'togli') { Togli }
	Scrivi 'fine'
	$finestra.Close()
})
$finestra.Add_Shown({ $avvio.Start() })
Scrivi '---'
[void]$finestra.ShowDialog()
if ($com) { $com.Close() }
