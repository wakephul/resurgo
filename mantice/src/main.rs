//! mantice: legge l'hardware all'avvio e adatta resurgo al computer su cui gira.
//!
//! gira come root dal servizio openrc, prima che parta il desktop.
//!   mantice applica   legge l'hardware, applica le regolazioni, scrive il rapporto
//!   mantice mostra    stampa l'ultimo rapporto
//!   mantice sorveglia ventole e frequenza secondo la temperatura, ogni 5 secondi (vedi sorveglia.rs)
//!   mantice ripristina rimette ventole e frequenza come le lascia il bios
//!   mantice fascia    riscrive solo /run/mantice/fascia (dopo che resurgo-spazio ha allargato /var)
//!
//! cosa regola si puo' spegnere riga per riga in /var/lib/mantice/disattivati (memoria, processore, disco,
//! grafica, batteria, ventole). il file e' di root: il benvenuto della shell passa da
//! "doas mantice disattiva AREA" / "riattiva AREA", con una regola doas per ogni comando esatto.
//! in /var/lib/mantice/fatto ogni regolazione ha la sua area (area<TAB>testo), per il benvenuto.
//! solo libreria standard: un eseguibile piccolo.

mod sorveglia;

use std::fs;
use std::path::Path;
use std::process::Command;

const RUN: &str = "/run/mantice";
const RAPPORTO: &str = "/var/lib/mantice/rapporto";
const DISATTIVATI: &str = "/var/lib/mantice/disattivati";
const FATTO: &str = "/var/lib/mantice/fatto";

struct Hardware {
    ram_mb: u64,
    processore: String,
    nuclei: usize,
    aes: bool,
    livello_x86: Option<u8>, // x86-64-v1/v2/v3 dai flag del processore, None fuori da x86
    dischi: Vec<(String, bool)>, // nome, meccanico
    grafica: Vec<String>,        // driver del kernel
    cpufreq: bool,
    temperature: Vec<(String, f64)>,
    ventole: Vec<String>,
    batterie: Vec<String>,
}

/// regolazioni per fascia di memoria
struct Profilo {
    zram_percento: u64,
    swappiness: u32,
    schede_attive: u32, // 0 = nessun limite
}

/// per le prove: con MANTICE_RADICE=/tmp/finto, /sys e /proc si leggono e scrivono li' dentro
fn rad(percorso: impl AsRef<Path>) -> String {
    let p = percorso.as_ref().to_string_lossy().into_owned();
    match std::env::var("MANTICE_RADICE") {
        Ok(r) if !r.is_empty() && ["/sys", "/proc", "/run"].iter().any(|x| p.starts_with(x)) => format!("{}{}", r, p),
        _ => p,
    }
}

fn leggi(percorso: impl AsRef<Path>) -> Option<String> {
    fs::read_to_string(rad(percorso)).ok().map(|s| s.trim().to_string())
}

fn scrivi(percorso: impl AsRef<Path>, valore: &str) -> Result<(), String> {
    let p = rad(percorso);
    fs::write(&p, valore).map_err(|e| format!("{}: {}", p, e))
}

fn esiste(percorso: impl AsRef<Path>) -> bool {
    Path::new(&rad(percorso)).exists()
}

fn voci(cartella: &str) -> Vec<String> {
    let mut v: Vec<String> = fs::read_dir(rad(cartella))
        .map(|d| d.filter_map(|e| e.ok()).map(|e| e.file_name().to_string_lossy().into_owned()).collect())
        .unwrap_or_default();
    v.sort();
    v
}

fn comando(programma: &str, argomenti: &[&str]) -> Result<(), String> {
    match Command::new(programma).args(argomenti).output() {
        Ok(o) if o.status.success() => Ok(()),
        Ok(o) => Err(format!("{} {}: {}", programma, argomenti.join(" "), String::from_utf8_lossy(&o.stderr).trim())),
        Err(e) => Err(format!("{}: {}", programma, e)),
    }
}

fn rileva() -> Hardware {
    let meminfo = leggi("/proc/meminfo").unwrap_or_default();
    let ram_kb: u64 = meminfo
        .lines()
        .find(|l| l.starts_with("MemTotal:"))
        .and_then(|l| l.split_whitespace().nth(1))
        .and_then(|n| n.parse().ok())
        .unwrap_or(0);

    let cpuinfo = leggi("/proc/cpuinfo").unwrap_or_default();
    let campo = |nome: &str| {
        cpuinfo
            .lines()
            .find(|l| l.starts_with(nome))
            .and_then(|l| l.split_once(':'))
            .map(|(_, v)| v.trim().to_string())
    };
    let processore = campo("model name").or_else(|| campo("Hardware")).or_else(|| campo("CPU part")).unwrap_or_else(|| "sconosciuto".into());
    let nuclei = cpuinfo.lines().filter(|l| l.starts_with("processor")).count().max(1);
    let flag = campo("flags").or_else(|| campo("Features")).unwrap_or_default();
    let aes = flag.split_whitespace().any(|f| f == "aes");
    let livello_x86 = cfg!(any(target_arch = "x86", target_arch = "x86_64")).then(|| livello_x86(&flag));

    let dischi = voci("/sys/block")
        .into_iter()
        .filter(|n| !["loop", "ram", "zram", "dm-", "sr", "fd"].iter().any(|p| n.starts_with(p)))
        .map(|n| {
            let meccanico = leggi(format!("/sys/block/{}/queue/rotational", n)).as_deref() == Some("1");
            (n, meccanico)
        })
        .collect();

    let grafica = voci("/sys/class/drm")
        .into_iter()
        .filter(|n| n.starts_with("card") && !n.contains('-'))
        .filter_map(|n| fs::read_link(rad(format!("/sys/class/drm/{}/device/driver", n))).ok())
        .filter_map(|p| p.file_name().map(|f| f.to_string_lossy().into_owned()))
        .collect();

    let temperature = voci("/sys/class/thermal")
        .into_iter()
        .filter(|n| n.starts_with("thermal_zone"))
        .filter_map(|n| {
            let t: f64 = leggi(format!("/sys/class/thermal/{}/temp", n))?.parse().ok()?;
            Some((leggi(format!("/sys/class/thermal/{}/type", n)).unwrap_or(n), t / 1000.0))
        })
        .collect();

    let ventole = voci("/sys/class/hwmon")
        .into_iter()
        .filter(|n| esiste(format!("/sys/class/hwmon/{}/pwm1", n)))
        .map(|n| leggi(format!("/sys/class/hwmon/{}/name", n)).unwrap_or(n))
        .chain(esiste("/proc/acpi/ibm/fan").then(|| "thinkpad".to_string()))
        .collect();

    let batterie = voci("/sys/class/power_supply")
        .into_iter()
        .filter(|n| leggi(format!("/sys/class/power_supply/{}/type", n)).as_deref() == Some("Battery"))
        .collect();

    Hardware {
        ram_mb: ram_kb / 1024,
        processore,
        nuclei,
        aes,
        livello_x86,
        dischi,
        grafica,
        cpufreq: esiste("/sys/devices/system/cpu/cpu0/cpufreq"),
        temperature,
        ventole,
        batterie,
    }
}

fn profilo(ram_mb: u64) -> Profilo {
    // le soglie stanno un po' sopra 1 e 2 GB: il kernel si tiene una parte della memoria
    match ram_mb {
        0..=1200 => Profilo { zram_percento: 100, swappiness: 150, schede_attive: 2 },
        1201..=2500 => Profilo { zram_percento: 50, swappiness: 120, schede_attive: 6 },
        _ => Profilo { zram_percento: 25, swappiness: 100, schede_attive: 0 },
    }
}

/// x86-64-v2: i flag dei processori dal 2009 circa (core i, phenom ii no); v3: avx2 e compagni (dal 2013)
fn livello_x86(flag: &str) -> u8 {
    let ha = |elenco: &[&str]| elenco.iter().all(|f| flag.split_whitespace().any(|x| x == *f));
    if !ha(&["lm", "cx16", "lahf_lm", "popcnt", "sse4_1", "sse4_2", "ssse3"]) {
        1
    } else if !ha(&["avx", "avx2", "bmi1", "bmi2", "f16c", "fma", "abm", "movbe", "xsave"]) {
        2
    } else {
        3
    }
}

/// che programmi reggere: leggero, normale o completo. un sistema a 32 bit non e' mai completo
fn fascia(bit: u32, livello_x86: Option<u8>, nuclei: usize, ram_mb: u64, var_libero_mb: u64) -> &'static str {
    if ram_mb <= 1200 || nuclei == 1 || var_libero_mb < 1500 {
        "leggero"
    } else if ram_mb > 2500 && bit == 64 && nuclei >= 2 && var_libero_mb >= 4000 && livello_x86.map_or(true, |l| l >= 2) {
        "completo"
    } else {
        "normale"
    }
}

/// lo spazio libero dei dati: la libreria standard non ha statvfs, lo chiedo a df
fn var_libero_mb() -> u64 {
    Command::new("df")
        .args(["-Pm", "/var"])
        .output()
        .ok()
        .and_then(|o| String::from_utf8_lossy(&o.stdout).lines().nth(1)?.split_whitespace().nth(3)?.parse().ok())
        .unwrap_or(0)
}

/// /run/mantice/fascia: righe chiave=valore, per la shell (pagina questo computer, poi i programmi)
fn scrivi_fascia(hw: &Hardware) -> Result<(), String> {
    let bit = usize::BITS;
    let libero = var_libero_mb();
    let livello = hw.livello_x86.map(|l| l.to_string()).unwrap_or_default();
    // ponytail: basta un disco meccanico qualsiasi, non per forza quello dei dati
    let meccanico = if hw.dischi.iter().any(|(_, m)| *m) { "si" } else { "no" };
    let testo = format!(
        "fascia={}\nbit={}\nlivello_x86={}\nnuclei={}\nram_mb={}\nvar_libero_mb={}\ndisco_meccanico={}\n",
        fascia(bit, hw.livello_x86, hw.nuclei, hw.ram_mb, libero),
        bit,
        livello,
        hw.nuclei,
        hw.ram_mb,
        libero,
        meccanico
    );
    let _ = fs::create_dir_all(rad(RUN));
    scrivi(format!("{}/fascia", RUN), &testo)
}

/// memoria compressa in ram (zram) come swap. earlyoom e' sempre acceso dal suo servizio: se lo accendesse mantice,
/// openrc lo spegnerebbe passando dalla fase di avvio a quella normale
fn memoria(hw: &Hardware, p: &Profilo, fatto: &mut Vec<String>) -> Result<(), String> {
    if !esiste("/sys/block/zram0") {
        comando("modprobe", &["zram", "num_devices=1"])?;
    }
    let attiva = leggi("/proc/swaps").unwrap_or_default().contains("zram0");
    if !attiva {
        // lz4 e' il piu' leggero per i processori vecchi; se manca resta quello del kernel
        let algoritmo = if scrivi("/sys/block/zram0/comp_algorithm", "lz4").is_ok() { "lz4" } else { "lzo-rle" };
        let byte = hw.ram_mb * 1024 * 1024 * p.zram_percento / 100;
        scrivi("/sys/block/zram0/disksize", &byte.to_string())?;
        comando("mkswap", &["/dev/zram0"])?;
        comando("swapon", &["-p", "100", "/dev/zram0"])?;
        fatto.push(format!("memoria compressa (zram, {}) da {} MB", algoritmo, byte / 1024 / 1024));
    }
    scrivi("/proc/sys/vm/swappiness", &p.swappiness.to_string())?;
    // con zram leggere una pagina alla volta e' piu' veloce che leggerne otto
    scrivi("/proc/sys/vm/page-cluster", "0")?;
    fatto.push(format!("swappiness {}", p.swappiness));
    Ok(())
}

/// regolazione della frequenza orientata al risparmio: scalda meno, ventole piu' piano
fn processore(hw: &Hardware, fatto: &mut Vec<String>) -> Result<(), String> {
    if !hw.cpufreq {
        fatto.push("frequenza del processore non regolabile, lasciata com'è".into());
        return Ok(());
    }
    let disponibili = leggi("/sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors").unwrap_or_default();
    let scelta = ["schedutil", "ondemand", "powersave"]
        .into_iter()
        .find(|g| disponibili.split_whitespace().any(|d| d == *g))
        .ok_or_else(|| format!("nessuna regolazione adatta tra: {}", disponibili))?;
    for cpu in voci("/sys/devices/system/cpu").iter().filter(|n| n.starts_with("cpu") && n[3..].chars().all(|c| c.is_ascii_digit())) {
        scrivi(format!("/sys/devices/system/cpu/{}/cpufreq/scaling_governor", cpu), scelta)?;
    }
    fatto.push(format!("frequenza del processore: {}", scelta));
    Ok(())
}

/// dischi meccanici: bfq, che tiene reattivo il sistema mentre il disco lavora
fn disco(hw: &Hardware, fatto: &mut Vec<String>) -> Result<(), String> {
    for (nome, meccanico) in &hw.dischi {
        if *meccanico {
            scrivi(format!("/sys/block/{}/queue/scheduler", nome), "bfq")?;
            fatto.push(format!("{}: disco meccanico, accesso con bfq", nome));
        }
    }
    Ok(())
}

/// per ora il desktop si disegna sempre col processore: e' l'unica strada che funziona su tutte le schede.
/// ponytail: l'accelerazione con la gpu andra' accesa solo sui driver provati (crocus, iris, r600).
fn grafica(fatto: &mut Vec<String>) -> Result<(), String> {
    scrivi(format!("{}/ambiente", RUN), "WLR_RENDERER=pixman\n")?;
    fatto.push("desktop disegnato col processore".into());
    Ok(())
}

/// batteria: carica fermata all'80% dove il kernel lo permette (thinkpad e molti altri), per non rovinarla
fn batteria(hw: &Hardware, fatto: &mut Vec<String>) -> Result<(), String> {
    if hw.batterie.is_empty() {
        fatto.push("nessuna batteria".into());
        return Ok(());
    }
    for b in &hw.batterie {
        let fine = format!("/sys/class/power_supply/{}/charge_control_end_threshold", b);
        let inizio = format!("/sys/class/power_supply/{}/charge_control_start_threshold", b);
        if esiste(&fine) {
            // prima la fine: l'inizio dev'essere sempre sotto la fine
            scrivi(&fine, "80")?;
            if esiste(&inizio) {
                scrivi(&inizio, "75")?;
            }
            fatto.push(format!("{}: carica fermata all'80% (riparte sotto il 75%)", b));
        } else {
            fatto.push(format!("{}: questa batteria non permette di fermare la carica", b));
        }
    }
    Ok(())
}

/// le ventole le comanda il servizio mantice-sorveglia: qui si dice solo quali
fn ventole(fatto: &mut Vec<String>) -> Result<(), String> {
    let v = sorveglia::trova_ventole();
    if v.is_empty() {
        fatto.push("nessuna ventola comandabile: le regola il bios".into());
    } else {
        fatto.push(format!("{} ventole comandate in base alla temperatura, al bios sopra gli 80 gradi", v.len()));
    }
    Ok(())
}

const AREE: [&str; 6] = ["memoria", "processore", "disco", "grafica", "batteria", "ventole"];

/// il file delle regolazioni spente esiste sempre, di root e leggibile da tutti
fn prepara_disattivati() {
    if !Path::new(DISATTIVATI).exists() {
        let _ = fs::write(DISATTIVATI, "");
    }
}

/// mantice disattiva|riattiva AREA: solo aree conosciute, il file lo scrive root
fn cambia_area(spegni: bool, area: Option<&str>) -> i32 {
    let Some(area) = area.filter(|a| AREE.contains(a)) else {
        eprintln!("area sconosciuta: le aree sono {}", AREE.join(", "));
        return 2;
    };
    let _ = fs::create_dir_all(Path::new(DISATTIVATI).parent().unwrap());
    let mut spente: Vec<String> = leggi(DISATTIVATI)
        .unwrap_or_default()
        .lines()
        .map(|l| l.trim().to_string())
        .filter(|l| AREE.contains(&l.as_str()) && l != area)
        .collect();
    if spegni {
        spente.push(area.to_string());
    }
    spente.sort();
    let testo: String = spente.iter().map(|a| format!("{}\n", a)).collect();
    match fs::write(DISATTIVATI, testo) {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("{}: {}", DISATTIVATI, e);
            1
        }
    }
}

fn applica() -> i32 {
    let hw = rileva();
    let p = profilo(hw.ram_mb);
    let disattivati = leggi(DISATTIVATI).unwrap_or_default();
    let spento = |voce: &str| disattivati.lines().any(|l| l.trim() == voce);
    let _ = fs::create_dir_all(RUN);
    let _ = fs::create_dir_all(Path::new(RAPPORTO).parent().unwrap());

    prepara_disattivati();
    let mut fatto = Vec::new();
    let mut per_area: Vec<(String, String)> = Vec::new();
    let mut errori = Vec::new();
    let passi: [(&str, Box<dyn Fn(&mut Vec<String>) -> Result<(), String>>); 6] = [
        ("memoria", Box::new(|f| memoria(&hw, &p, f))),
        ("processore", Box::new(|f| processore(&hw, f))),
        ("disco", Box::new(|f| disco(&hw, f))),
        ("grafica", Box::new(grafica)),
        ("batteria", Box::new(|f| batteria(&hw, f))),
        ("ventole", Box::new(ventole)),
    ];
    for (nome, passo) in passi.iter() {
        let inizio = fatto.len();
        if spento(nome) {
            fatto.push(format!("{}: spento a mano", nome));
        } else if let Err(e) = passo(&mut fatto) {
            errori.push(format!("{}: {}", nome, e));
        }
        for f in &fatto[inizio..] {
            per_area.push((nome.to_string(), f.clone()));
        }
    }
    let elenco: String = per_area.iter().map(|(a, t)| format!("{}\t{}\n", a, t)).collect();
    let _ = fs::write(FATTO, elenco);
    // favilla legge quante schede tenere sveglie
    if let Err(e) = scrivi(format!("{}/favilla", RUN), &format!("schede_attive={}\n", p.schede_attive)) {
        errori.push(e);
    }
    if let Err(e) = scrivi_fascia(&hw) {
        errori.push(e);
    }

    let mut r = String::new();
    r.push_str("Ho trovato\n");
    r.push_str(&format!("  processore: {} ({} nuclei{})\n", hw.processore, hw.nuclei, if hw.aes { ", con AES-NI" } else { "" }));
    r.push_str(&format!("  memoria: {} MB\n", hw.ram_mb));
    for (nome, meccanico) in &hw.dischi {
        r.push_str(&format!("  disco {}: {}\n", nome, if *meccanico { "meccanico" } else { "a stato solido" }));
    }
    r.push_str(&format!("  scheda grafica: {}\n", if hw.grafica.is_empty() { "nessun driver".into() } else { hw.grafica.join(", ") }));
    for (zona, t) in &hw.temperature {
        r.push_str(&format!("  temperatura {}: {:.0} gradi\n", zona, t));
    }
    r.push_str(&format!("  ventole comandabili: {}\n", if hw.ventole.is_empty() { "nessuna".into() } else { hw.ventole.join(", ") }));
    r.push_str(&format!("  batteria: {}\n", if hw.batterie.is_empty() { "nessuna".into() } else { hw.batterie.join(", ") }));
    r.push_str("\nHo fatto\n");
    for f in &fatto {
        r.push_str(&format!("  {}\n", f));
    }
    r.push_str(&format!(
        "  schede del browser sveglie: {}\n  cifratura del disco consigliata: {}\n",
        if p.schede_attive == 0 { "senza limite".into() } else { p.schede_attive.to_string() },
        if hw.aes { "aes-xts" } else { "adiantum (il processore non ha AES-NI)" }
    ));
    if !errori.is_empty() {
        r.push_str("\nNon sono riuscito\n");
        for e in &errori {
            r.push_str(&format!("  {}\n", e));
        }
    }
    let _ = fs::write(RAPPORTO, &r);
    print!("{}", r);
    if errori.is_empty() { 0 } else { 1 }
}

fn main() {
    let codice = match std::env::args().nth(1).as_deref() {
        Some("applica") => applica(),
        Some("sorveglia") => sorveglia::sorveglia(),
        Some("utile") => sorveglia::utile(),
        Some("disattiva") => cambia_area(true, std::env::args().nth(2).as_deref()),
        Some("riattiva") => cambia_area(false, std::env::args().nth(2).as_deref()),
        Some("ripristina") => sorveglia::ripristina(),
        Some("fascia") => match scrivi_fascia(&rileva()) {
            Ok(()) => 0,
            Err(e) => {
                eprintln!("{}", e);
                1
            }
        },
        Some("mostra") => match leggi(RAPPORTO) {
            Some(r) => {
                println!("{}", r);
                0
            }
            None => {
                eprintln!("nessun rapporto: mantice non è ancora partito");
                1
            }
        },
        _ => {
            eprintln!("uso: mantice applica | mostra | fascia | sorveglia | ripristina | disattiva AREA | riattiva AREA");
            2
        }
    };
    std::process::exit(codice);
}

#[cfg(test)]
mod prove {
    use super::*;

    /// un /sys finto con ventola it87, thinkpad, batteria e cpufreq: la curva, il bios sopra 80 gradi,
    /// il sensore che sparisce, la frequenza che scende, la batteria all'80%
    #[test]
    fn ventole_temperatura_batteria() {
        use sorveglia::*;
        let radice = std::env::temp_dir().join(format!("mantice-prova-{}", std::process::id()));
        let _ = fs::remove_dir_all(&radice);
        let metti = |p: &str, v: &str| {
            let f = radice.join(p.trim_start_matches('/'));
            fs::create_dir_all(f.parent().unwrap()).unwrap();
            fs::write(f, v).unwrap();
        };
        let vedi = |p: &str| fs::read_to_string(radice.join(p.trim_start_matches('/'))).unwrap();
        metti("/sys/class/thermal/thermal_zone0/temp", "45000");
        metti("/sys/class/hwmon/hwmon0/name", "it87");
        metti("/sys/class/hwmon/hwmon0/pwm1", "255");
        metti("/sys/class/hwmon/hwmon0/pwm1_enable", "2");
        metti("/sys/class/hwmon/hwmon1/name", "pippo");
        metti("/sys/class/hwmon/hwmon1/pwm1", "255");
        metti("/sys/class/hwmon/hwmon1/pwm1_enable", "2");
        metti("/proc/acpi/ibm/fan", "status: enabled\nlevel: auto\ncommands: level <level> (<level> is 0-7, auto)");
        metti("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_min_freq", "800000");
        metti("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", "2000000");
        metti("/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq", "2000000");
        metti("/sys/class/power_supply/BAT0/type", "Battery");
        metti("/sys/class/power_supply/BAT0/charge_control_end_threshold", "100");
        metti("/sys/class/power_supply/BAT0/charge_control_start_threshold", "0");
        std::env::set_var("MANTICE_RADICE", &radice);

        // solo i driver conosciuti: it87 si', pippo no; piu' il thinkpad
        let v = trova_ventole();
        assert_eq!(v.len(), 2, "{:?}", v);
        assert!(!vedi("/sys/class/hwmon/hwmon1/pwm1_enable").contains('1'));

        // fresco: 30% e frequenza al massimo
        let stato = giro(&v, false);
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1_enable"), "1");
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1"), "77");
        assert_eq!(vedi("/proc/acpi/ibm/fan"), "level 2");
        assert!(stato.contains("ventole al 30%"), "{}", stato);

        // a meta' strada: 65%
        metti("/sys/class/thermal/thermal_zone0/temp", "62500");
        giro(&v, false);
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1"), "166");

        // sopra 80: ventole al bios (valore originale), frequenza giu' di un decimo, mai sotto il 30%
        metti("/sys/class/thermal/thermal_zone0/temp", "85000");
        let stato = giro(&v, false);
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1_enable"), "2");
        assert_eq!(vedi("/proc/acpi/ibm/fan"), "level auto");
        assert_eq!(vedi("/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq"), "1880000");
        for _ in 0..20 {
            giro(&v, false);
        }
        assert_eq!(vedi("/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq"), "1160000");
        assert!(stato.contains("al bios"), "{}", stato);

        // si raffredda: la frequenza risale
        metti("/sys/class/thermal/thermal_zone0/temp", "60000");
        giro(&v, false);
        assert_eq!(vedi("/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq"), "1280000");

        // un sensore impossibile (scollegato) non conta se un altro legge bene
        metti("/sys/class/hwmon/hwmon0/temp1_input", "150000");
        let stato = giro(&v, false);
        assert!(stato.starts_with("60 gradi"), "{}", stato);
        // se restano solo letture impossibili: ventole al bios
        metti("/sys/class/thermal/thermal_zone0/temp", "200000");
        let stato = giro(&v, false);
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1_enable"), "2");
        assert!(stato.contains("non leggibile"), "{}", stato);
        fs::remove_file(radice.join("sys/class/hwmon/hwmon0/temp1_input")).unwrap();
        metti("/sys/class/thermal/thermal_zone0/temp", "60000");
        giro(&v, false);

        // ripristina senza che sorveglia abbia toccato niente: non scrive nulla
        let prima = vedi("/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq");
        assert_eq!(ripristina(), 0);
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1_enable"), "1");
        assert_eq!(vedi("/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq"), prima);
        // dopo che sorveglia le ha toccate: ventole al bios, frequenza al massimo
        metti("/run/mantice/ventole-originali", "/sys/class/hwmon/hwmon0/pwm1_enable\t2\n");
        metti("/run/mantice/frequenza-toccata", "");
        // il /proc vero si rigenera a ogni lettura, quello finto no
        metti("/proc/acpi/ibm/fan", "status: enabled\nlevel: 4\ncommands: level <level> (<level> is 0-7, auto)");
        assert_eq!(ripristina(), 0);
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1_enable"), "2");
        assert_eq!(vedi("/proc/acpi/ibm/fan"), "level auto");
        assert_eq!(vedi("/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq"), "2000000");
        giro(&v, false);

        // all'avvio la ventola era gia' in manuale: l'originale da rimettere e' comunque l'automatico
        metti("/sys/class/hwmon/hwmon0/pwm1_enable", "1");
        let v2 = trova_ventole();
        assert!(v2.iter().any(|x| matches!(x, Ventola::Pwm { originale, .. } if originale == "2")), "{:?}", v2);

        // il sensore sparisce: ventole al bios
        fs::remove_file(radice.join("sys/class/thermal/thermal_zone0/temp")).unwrap();
        let stato = giro(&v, false);
        assert_eq!(vedi("/sys/class/hwmon/hwmon0/pwm1_enable"), "2");
        assert!(stato.contains("non leggibile"), "{}", stato);

        // batteria
        let hw = rileva();
        let mut fatto = Vec::new();
        batteria(&hw, &mut fatto).unwrap();
        assert_eq!(vedi("/sys/class/power_supply/BAT0/charge_control_end_threshold"), "80");
        assert_eq!(vedi("/sys/class/power_supply/BAT0/charge_control_start_threshold"), "75");

        std::env::remove_var("MANTICE_RADICE");
        let _ = fs::remove_dir_all(&radice);
    }

    #[test]
    fn curva_delle_ventole() {
        assert_eq!(sorveglia::curva(30.0), 0.3);
        assert_eq!(sorveglia::curva(75.0), 1.0);
        assert!((sorveglia::curva(62.5) - 0.65).abs() < 1e-9);
    }

    #[test]
    fn fasce_di_memoria() {
        assert_eq!(profilo(480).schede_attive, 2);
        assert_eq!(profilo(970).zram_percento, 100);
        assert_eq!(profilo(1990).schede_attive, 6);
        assert_eq!(profilo(3900).schede_attive, 0);
    }

    #[test]
    fn fasce_dei_programmi() {
        // pc del 2008: 1 GB, 2 nuclei
        assert_eq!(fascia(64, Some(1), 2, 970, 20000), "leggero");
        // un solo nucleo, o poco spazio libero
        assert_eq!(fascia(64, Some(2), 1, 3900, 20000), "leggero");
        assert_eq!(fascia(64, Some(2), 4, 3900, 1400), "leggero");
        // 2 GB
        assert_eq!(fascia(64, Some(2), 2, 1990, 20000), "normale");
        // 4 GB, 64 bit, x86-64-v2, spazio: completo
        assert_eq!(fascia(64, Some(2), 2, 3900, 4000), "completo");
        // ma non con poco spazio, a 32 bit o con un processore senza sse4.2
        assert_eq!(fascia(64, Some(2), 2, 3900, 3999), "normale");
        assert_eq!(fascia(32, Some(3), 4, 3900, 20000), "normale");
        assert_eq!(fascia(64, Some(1), 4, 3900, 20000), "normale");
        // fuori da x86 il livello non conta
        assert_eq!(fascia(64, None, 4, 3900, 20000), "completo");

        let core2 = "fpu cx8 cmov mmx sse sse2 lm cx16 lahf_lm ssse3 sse4_1";
        assert_eq!(livello_x86(core2), 1);
        let nehalem = "fpu cx8 cmov mmx sse sse2 lm cx16 lahf_lm ssse3 sse4_1 sse4_2 popcnt";
        assert_eq!(livello_x86(nehalem), 2);
        let haswell = format!("{} avx avx2 bmi1 bmi2 f16c fma abm movbe xsave", nehalem);
        assert_eq!(livello_x86(&haswell), 3);
    }
}
