# toglie resurgo da windows: la voce del menu di avvio, grub nella partizione efi, C:\Resurgo e se stesso.
# installa.ps1 lo copia in %ProgramData%\Resurgo con voce.txt e lo fa partire a ogni avvio di windows
# (operazione pianificata "Resurgo"): finche' C:\Resurgo\sistema.img c'e' non fa niente. quando non c'e'
# piu' (l'installatore di resurgo l'ha tolto, o qualcuno l'ha cancellato) fa pulizia.
# -Subito pulisce comunque (il pulsante "Togli Resurgo"). installa.ps1 lo carica anche per le sue funzioni.
param([switch]$Subito)

# su windows a 64 bit una powershell a 32 bit vede System32 rediretto: bcdedit e gli altri stanno in Sysnative
function Strumento([string]$nome) {
	$s = "$env:windir\Sysnative\$nome.exe"
	if (Test-Path $s) { return $s }
	return "$env:windir\System32\$nome.exe"
}

# la partizione efi con una lettera libera (mountvol /S), oppure '' se non si puo'
function MontaEsp {
	$usate = @([System.IO.DriveInfo]::GetDrives() | ForEach-Object { $_.Name.Substring(0, 1) })
	foreach ($l in 'S','R','Q','P','O','N','M','Z','Y','X','W','V','U','T') {
		if ($usate -notcontains $l) {
			& (Strumento mountvol) "${l}:" /S | Out-Null
			if ($LASTEXITCODE -eq 0) { return "${l}:" }
			return ''
		}
	}
	return ''
}
function SmontaEsp([string]$l) { if ($l) { & (Strumento mountvol) $l /D | Out-Null } }

# toglie tutto quello che sa; scrive su $log cosa ha fatto. torna il numero di cose che non e' riuscito a togliere
function TogliResurgo {
	$dati = Join-Path $env:ProgramData 'Resurgo'
	$errori = 0
	$voce = ''; $efi = ''
	if (Test-Path "$dati\voce.txt") {
		foreach ($r in (Get-Content "$dati\voce.txt")) {
			if ($r -match '^voce=(.+)$') { $voce = $matches[1] }
			if ($r -match '^efi=(.+)$') { $efi = $matches[1] }
		}
	}
	$bcd = Strumento bcdedit
	if ($voce) {
		& $bcd /enum $voce | Out-Null
		if ($LASTEXITCODE -eq 0) { & $bcd /delete $voce | Out-Null; if ($LASTEXITCODE -ne 0) { $errori++ } }
	}
	if ($efi) {
		$esp = MontaEsp
		if ($esp) {
			Remove-Item "$esp$efi" -Force -ErrorAction SilentlyContinue
			$cartella = Split-Path -Parent "$esp$efi"
			if (-not (Get-ChildItem $cartella -Force -ErrorAction SilentlyContinue)) { Remove-Item $cartella -Force -ErrorAction SilentlyContinue }
			if (Test-Path "$esp$efi") { $errori++ }
			SmontaEsp $esp
		} else { $errori++ }
	}
	$sistema = Join-Path $env:SystemDrive 'Resurgo'
	if (Test-Path $sistema) { Remove-Item $sistema -Recurse -Force -ErrorAction SilentlyContinue }
	if (Test-Path $sistema) { $errori++ }
	& (Strumento schtasks) /delete /tn Resurgo /f 2>&1 | Out-Null
	if ($errori -eq 0) { Remove-Item $dati -Recurse -Force -ErrorAction SilentlyContinue }
	return $errori
}

# lanciato da solo (non caricato con ". pulisci.ps1")
if ($MyInvocation.InvocationName -ne '.') {
	if (-not $Subito -and (Test-Path (Join-Path $env:SystemDrive 'Resurgo\sistema.img'))) { exit 0 }
	exit (TogliResurgo)
}
