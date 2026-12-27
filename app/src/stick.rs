// The USB update stick: lists removable USB drives, checks a stick's layout against what the stock bootloader
// reads (docs/reports/usb-stick.md), and writes FW-NEW.bin into its root folder with our own small FAT writer,
// then reads it back. The same writer runs on disk image files in the tests and on the stick through udisks2.
//
// Hard rules: only a drive the filter in usb_drives() passes is ever opened, and it is picked again (path, model
// and size all the same) right before each step, so a swapped drive is refused. Formatting happens only when the
// page asks after its confirmation. Nothing is written outside the one volume the bootloader would read.
use serde::Serialize;
use serde_json::Value;
use std::io::{Read, Seek, SeekFrom, Write};

/// The bootloader's file, as a FAT short name: `FW-NEW.BIN` (FatFs without long names; case is ignored).
pub const NAME83: [u8; 11] = *b"FW-NEW  BIN";
const SS: u64 = 512;
/// FAT32's own limits: a folder has at most 65,536 entries of 32 bytes, a file one byte less than 4 GiB.
const ROOT_MAX: u64 = 65_536 * 32;
const FILE_MAX: u64 = u32::MAX as u64;

// tools/make-update.py's checks, the same numbers
const APP_BASE: u32 = 0x0802_0000;
const APP_END: u32 = 0x0818_0000; // the end of sector 11 (layout-11); the page asks first past sector 9 (fwimage.js stickAsk)
const FLASH_WORD: usize = 32;
const SP_LOW: u32 = 0x2400_0000;
const SP_HIGH: u32 = 0x2410_0000;
const BOOT_MAX: usize = 0x1E_0000;
/// The test images' texts, never on a stick: "text<tab>what the refusal says" a line, "#" a comment.
const TEST_IMAGES: &str = include_str!("../../tools/test-images.txt");

fn test_images() -> impl Iterator<Item = (&'static str, &'static str)> {
    TEST_IMAGES.lines().filter(|l| !l.starts_with('#')).filter_map(|l| l.split_once('\t'))
}
fn u16le(b: &[u8], o: usize) -> u32 {
    u16::from_le_bytes([b[o], b[o + 1]]) as u32
}
fn u32le(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]])
}

/// As fwimage.js cutShort: the words for a file that ends before its firmware does, going by the record an image holds
/// since 1.0-beta1-test.16; None for a whole one, and for an image with no record.
fn cut_short(img: &[u8]) -> Option<String> {
    const SECTOR: usize = 0x20000;
    let head = &img[..img.len().min(SECTOR + 7)];
    let at = head.windows(8).position(|w| w == b"OPMIMSUM")?;
    if at + 24 > img.len() || u32le(img, at + 8) != APP_BASE {
        return None;
    }
    let end = u32le(img, at + 12).max(u32le(img, at + 20));
    let size = end.checked_sub(APP_BASE)? as usize;
    if end > 0x0820_0000 || img.len() >= size {
        return None;
    }
    Some(format!("the download is incomplete: the file has {} of the {size} bytes of its firmware. Download it again", img.len()))
}

/// FW-NEW.bin as tools/make-update.py makes it: the image padded with 0xFF to a whole flash word, or its refusals.
pub fn update_file(img: &[u8]) -> Result<Vec<u8>, Vec<String>> {
    if img.len() < 8 {
        return Err(vec![format!("image too short for a vector table ({} bytes)", img.len())]);
    }
    let (sp, reset) = (u32le(img, 0), u32le(img, 4));
    let mut errs = Vec::new();
    if !(SP_LOW < sp && sp < SP_HIGH) {
        errs.push(format!("stack pointer 0x{sp:08x} outside 0x{SP_LOW:08x}-0x{SP_HIGH:08x}"));
    }
    let end = APP_BASE as u64 + img.len() as u64;
    if reset & 1 == 0 {
        errs.push(format!("reset vector 0x{reset:08x} is not a Thumb address"));
    } else if !((APP_BASE as u64) <= (reset & !1) as u64 && ((reset & !1) as u64) < end) {
        errs.push(format!("reset vector 0x{reset:08x} outside the image (0x{APP_BASE:08x}-0x{end:08x})"));
    }
    for (text, what) in test_images() {
        if img.windows(text.len()).any(|w| w == text.as_bytes()) {
            errs.push(format!("this is {what}"));
        }
    }
    errs.extend(cut_short(img));
    let mut padded = img.to_vec();
    padded.resize(img.len() + (FLASH_WORD - img.len() % FLASH_WORD) % FLASH_WORD, 0xFF);
    let pend = APP_BASE as u64 + padded.len() as u64;
    if pend > APP_END as u64 || padded.len() > BOOT_MAX {
        errs.push(format!("image of {} bytes ends at 0x{pend:08x}, past sector 11 (0x{APP_END:08x})", padded.len()));
    }
    if errs.is_empty() { Ok(padded) } else { Err(errs) }
}

// ---- which drives are offered ----

/// A drive the page may offer. `parts` are its partitions in table order, with what lsblk read of each.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct Drive {
    pub path: String,
    pub name: String,
    pub size: u64,
    pub model: String,
    pub sector: u64,
    pub fstype: String,
    pub fsver: String,
    pub pttype: String,
    pub parts: Vec<Part>,
    pub mounted: Vec<(String, String)>,
    /// Serial number and WWN (either may be empty), SCSI address (host:channel:target:LUN), and how many drives (LUNs)
    /// its USB device shows.
    pub serial: String,
    pub wwn: String,
    pub hctl: String,
    pub luns: usize,
    /// The kernel's device number (MAJ:MIN), to match a descriptor udisks2 opened to this listing (`same_device`).
    pub majmin: String,
    /// The file system on the whole drive, if any: label, UUID, used space (lsblk knows it only while mounted).
    pub label: String,
    pub uuid: String,
    pub ptuuid: String,
    pub used: Option<u64>,
    /// The same drive: path, model, size, serial and WWN.
    pub ident: String,
    /// The same drive with the same layout: `ident` plus the partition table, file systems, UUIDs and labels. The page
    /// sends it back; nothing is formatted or written unless a fresh listing still has it (`choose`).
    pub key: String,
}

#[derive(Debug, Clone, PartialEq, Serialize, Default)]
pub struct Part {
    pub name: String,
    pub fstype: String,
    pub fsver: String,
    pub label: String,
    pub uuid: String,
    pub size: u64,
    pub used: Option<u64>,
}

/// The lsblk columns read (MOUNTPOINTS needs util-linux 2.37; older ones get MOUNTPOINT, and /proc/self/mounts adds
/// the mounts it leaves out).
pub const LSBLK_COLS: [&str; 2] = [
    "NAME,MAJ:MIN,PATH,TYPE,TRAN,RM,HOTPLUG,RO,SIZE,LOG-SEC,VENDOR,MODEL,FSTYPE,FSVER,PTTYPE,SERIAL,WWN,HCTL,LABEL,UUID,PTUUID,FSUSED,MOUNTPOINTS",
    "NAME,MAJ:MIN,PATH,TYPE,TRAN,RM,HOTPLUG,RO,SIZE,LOG-SEC,VENDOR,MODEL,FSTYPE,FSVER,PTTYPE,SERIAL,WWN,HCTL,LABEL,UUID,PTUUID,FSUSED,MOUNTPOINT",
];
/// Mounts a stick may have: the desktop's own places for removable drives. A drive mounted anywhere else (/, /boot,
/// /home, swap...) is a disk the system is using and is never offered.
const STICK_MOUNTS: [&str; 3] = ["/run/media/", "/media/", "/mnt/"];
/// The largest drive the app formats or writes: 64 GiB, so every stick sold as 64 GB fits and a backup drive doesn't.
/// The loader itself reads up to 2 TiB (Read Capacity(10), docs/reports/usb-stick.md); the cap is ours, for safety.
pub const MAX_STICK: u64 = 64 << 30;

fn flag(v: &Value) -> bool {
    match v {
        Value::Bool(b) => *b,
        Value::String(s) => s.trim() == "1",
        Value::Number(n) => n.as_u64() == Some(1),
        _ => false,
    }
}
fn num(v: &Value) -> u64 {
    match v {
        Value::Number(n) => n.as_u64().unwrap_or(0),
        Value::String(s) => s.trim().parse().unwrap_or(0),
        _ => 0,
    }
}
fn opt(v: &Value) -> Option<u64> {
    if v.is_null() { None } else { Some(num(v)) }
}
fn text(v: &Value) -> String {
    v.as_str().unwrap_or("").trim().to_string()
}
fn mounts(d: &Value, extra: &[(String, String)], out: &mut Vec<(String, String)>) {
    let name = text(&d["name"]);
    out.extend(extra.iter().filter(|(n, _)| *n == name).cloned());
    let mut add = |m: &Value| {
        if let Some(s) = m.as_str() {
            if !s.is_empty() { out.push((name.clone(), s.to_string())); }
        }
    };
    match &d["mountpoints"] {
        Value::Array(a) => a.iter().for_each(&mut add),
        _ => add(&d["mountpoint"]),
    }
    if let Value::Array(c) = &d["children"] {
        c.iter().for_each(|k| mounts(k, extra, out));
    }
}
/// A kernel name safe to put in a udisks2 object path: letters and digits only.
fn plain_name(n: &str) -> bool {
    !n.is_empty() && n.bytes().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit())
}

/// The drives to offer, from `lsblk -J -b -o LSBLK_COLS`: whole disks on USB that the kernel marks removable (RM;
/// hot-plugged is not enough: every USB disk is, backup drives too), writable, not empty, named sdX, and mounted
/// nowhere but the removable-drive places. Everything else is left out. `plan` then refuses drives over MAX_STICK
/// and drives the loader can't read (not LUN 0, more than 2 LUNs on the device).
pub fn usb_drives(json: &str) -> Result<Vec<Drive>, String> {
    usb_drives_with(json, &[])
}

/// Mounts from /proc/self/mounts as (kernel name, mount point): every mount of a /dev node, so a drive mounted in two
/// places is seen in both, whatever lsblk shows.
pub fn proc_mounts(text: &str) -> Vec<(String, String)> {
    text.lines()
        .filter_map(|l| {
            let mut w = l.split_whitespace();
            let (src, mnt) = (w.next()?, w.next()?);
            Some((src.strip_prefix("/dev/")?.to_string(), mnt.replace("\\040", " ")))
        })
        .collect()
}

fn host(hctl: &str) -> Option<String> {
    hctl.split(':').next().filter(|h| !h.is_empty()).map(String::from)
}
fn lun(hctl: &str) -> Option<u32> {
    hctl.split(':').nth(3)?.parse().ok()
}

/// As `usb_drives`, with the mounts `extra` names too (from `proc_mounts`).
pub fn usb_drives_with(json: &str, extra: &[(String, String)]) -> Result<Vec<Drive>, String> {
    let v: Value = serde_json::from_str(json).map_err(|e| format!("could not read lsblk's list: {e}"))?;
    let all: Vec<&Value> = v["blockdevices"].as_array().into_iter().flatten().collect();
    let mut out = Vec::new();
    for &d in &all {
        let name = text(&d["name"]);
        let path = text(&d["path"]);
        let path = if path.is_empty() { format!("/dev/{name}") } else { path };
        let mut mounted = Vec::new();
        mounts(d, extra, &mut mounted);
        mounted.sort();
        mounted.dedup();
        let ok = text(&d["type"]) == "disk"
            && text(&d["tran"]) == "usb"
            && flag(&d["rm"])
            && !flag(&d["ro"])
            && num(&d["size"]) > 0
            && name.starts_with("sd")
            && plain_name(&name)
            && path == format!("/dev/{name}")
            && mounted.iter().all(|(_, m)| STICK_MOUNTS.iter().any(|p| m.starts_with(p)));
        if !ok {
            continue;
        }
        let hctl = text(&d["hctl"]);
        let luns = match host(&hctl) {
            Some(h) => all.iter().filter(|o| host(&text(&o["hctl"])).as_ref() == Some(&h)).count(),
            None => 0,
        };
        let parts: Vec<Part> = d["children"]
            .as_array()
            .into_iter()
            .flatten()
            .filter(|c| text(&c["type"]) == "part" && plain_name(&text(&c["name"])))
            .map(|c| Part {
                name: text(&c["name"]),
                fstype: text(&c["fstype"]),
                fsver: text(&c["fsver"]),
                label: text(&c["label"]),
                uuid: text(&c["uuid"]),
                size: num(&c["size"]),
                used: opt(&c["fsused"]),
            })
            .collect();
        let model = [text(&d["vendor"]), text(&d["model"])].iter().filter(|s| !s.is_empty()).cloned().collect::<Vec<_>>().join(" ");
        let model = if model.is_empty() { "USB drive".to_string() } else { model };
        let (size, serial, wwn) = (num(&d["size"]), text(&d["serial"]), text(&d["wwn"]));
        let (pttype, ptuuid, fstype, uuid, label) = (text(&d["pttype"]), text(&d["ptuuid"]), text(&d["fstype"]), text(&d["uuid"]), text(&d["label"]));
        let ident = format!("{path}|{model}|{size}|{serial}|{wwn}");
        let layout: Vec<String> = parts.iter().map(|p| format!("{}:{}:{}:{}", p.name, p.fstype, p.uuid, p.label)).collect();
        let key = format!("{ident}|{pttype}|{ptuuid}|{fstype}|{uuid}|{label}|{}", layout.join(","));
        out.push(Drive {
            path,
            name,
            size,
            model,
            sector: num(&d["log-sec"]),
            fstype,
            fsver: text(&d["fsver"]),
            pttype,
            parts,
            mounted,
            serial,
            wwn,
            hctl,
            luns,
            majmin: text(&d["maj:min"]).trim().to_string(),
            label,
            uuid,
            ptuuid,
            used: opt(&d["fsused"]),
            ident,
            key,
        });
    }
    Ok(out)
}

/// What the page shows before any write: from lsblk alone (no password). The bytes are checked again after opening.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct Plan {
    /// "write": the layout fits; "format": it doesn't, a format fixes it; "never": no format helps.
    pub action: String,
    pub layout: String,
    pub why: String,
}

fn fat_label(fsver: &str) -> String {
    if fsver.is_empty() { "FAT".into() } else { fsver.to_string() }
}

pub fn plan(d: &Drive) -> Plan {
    let p = |a: &str, l: String, w: &str| Plan { action: a.into(), layout: l, why: w.into() };
    if d.sector != 512 {
        return p("never", format!("{}-byte sectors", d.sector), "The radio reads only drives with 512-byte sectors. Use another stick.");
    }
    if d.size > MAX_STICK {
        return p("never", "larger than 64 GB".into(), "The app makes update sticks only on drives of 64 GB or less, so a backup drive is never erased by mistake. Use a smaller stick.");
    }
    match lun(&d.hctl) {
        Some(0) => {}
        Some(n) => return p("never", format!("drive {} of its USB device", n + 1), "The radio reads only the first drive (LUN 0) of a USB device: this is another slot of a card reader, or a stick with a CD-ROM part first. Use a plain stick."),
        None => return p("never", "SCSI address not known".into(), "lsblk gave no SCSI address (HCTL) for it, so the app can't check that the radio would read it."),
    }
    if d.luns > 2 {
        return p("never", format!("{} drives on one USB device", d.luns), "The radio's loader handles at most 2 drives (LUNs) on one device; more likely hangs it. Use a plain stick.");
    }
    let fat = |fstype: &str, fsver: &str, whr: String| -> Plan {
        if fstype != "vfat" {
            let what = if fstype.is_empty() { "no file system".to_string() } else { fstype.to_string() };
            return p("format", format!("{what}{whr}"), "The radio reads only FAT32 or FAT16.");
        }
        if fsver == "FAT12" {
            return p("format", format!("FAT12{whr}"), "This app writes only FAT32 or FAT16.");
        }
        p("write", format!("{}{whr}", fat_label(fsver)), "")
    };
    if d.fstype == "vfat" || (d.pttype.is_empty() && d.parts.is_empty()) {
        return fat(&d.fstype, &d.fsver, ", no partition table".into());
    }
    match d.pttype.as_str() {
        "dos" => {
            // the loader reads the four primary entries only: logical partitions (5 and up) don't count
            let prim: Vec<(u32, &Part)> = d
                .parts
                .iter()
                .filter_map(|q| q.name.strip_prefix(d.name.as_str())?.parse::<u32>().ok().filter(|n| (1..=4).contains(n)).map(|n| (n, q)))
                .collect();
            match prim.iter().find(|(_, q)| q.fstype == "vfat") {
                Some((n, q)) => fat("vfat", &q.fsver, format!(" on partition {n}")),
                None => match prim.first() {
                    Some((n, q)) => fat(&q.fstype, "", format!(" on partition {n}")),
                    None => fat("", "", ", no primary partition".into()),
                },
            }
        }
        "gpt" => p("format", "GPT partition table".into(), "The radio can't read a GPT partition table."),
        o => p("format", format!("{o} partition table"), "The radio reads only an MBR partition table or none."),
    }
}

// ---- the volume, as the bootloader finds it ----

#[derive(Debug, Clone, Copy, PartialEq, Serialize)]
pub enum Fat {
    Fat16,
    Fat32,
}

#[derive(Debug, Clone)]
pub struct Volume {
    pub start: u64,
    pub fat: Fat,
    spc: u64,
    fat_start: u64,
    fatsz: u64,
    nfats: u64,
    root_start: u64,
    root_ents: u64,
    root_clus: u32,
    data_start: u64,
    nclst: u32,
    fsinfo: u64,
}

#[derive(Debug, Clone, PartialEq)]
pub enum Problem {
    Blank,
    Gpt,
    NotFat(String),
    SectorSize(u32),
    Fat12,
    Damaged(String),
    Full(String),
    Io(String),
}

impl Problem {
    pub fn text(&self) -> String {
        match self {
            Problem::Blank => "The stick has no file system the radio can read.".into(),
            Problem::Gpt => "The stick has a GPT partition table, which the radio can't read.".into(),
            Problem::NotFat(w) => format!("The stick holds {w}; the radio reads only FAT32 or FAT16."),
            Problem::SectorSize(s) => format!("The file system uses {s}-byte sectors; the radio needs 512."),
            Problem::Fat12 => "The stick is FAT12; this app writes only FAT32 or FAT16.".into(),
            Problem::Damaged(w) => format!("The file system looks damaged: {w}."),
            Problem::Full(w) => w.clone(),
            Problem::Io(w) => format!("Could not read or write the stick: {w}."),
        }
    }
    /// A format fixes every problem but a read or write error.
    pub fn format_helps(&self) -> bool {
        !matches!(self, Problem::Io(_))
    }
}

impl From<std::io::Error> for Problem {
    fn from(e: std::io::Error) -> Self {
        Problem::Io(e.to_string())
    }
}

fn read_at<D: Read + Seek>(d: &mut D, off: u64, len: usize) -> Result<Vec<u8>, Problem> {
    let mut b = vec![0u8; len];
    d.seek(SeekFrom::Start(off))?;
    d.read_exact(&mut b)?;
    Ok(b)
}
fn write_at<D: Write + Seek>(d: &mut D, off: u64, b: &[u8]) -> Result<(), Problem> {
    d.seek(SeekFrom::Start(off))?;
    d.write_all(b)?;
    Ok(())
}

/// The stock bootloader's check_fs: 55AA, a jump, and "FAT" at 0x36 or "FAT32" at 0x52.
fn is_fat(b: &[u8]) -> bool {
    b[510] == 0x55 && b[511] == 0xAA && (b[0] == 0xE9 || (b[0] == 0xEB && b[2] == 0x90)) && (&b[0x36..0x39] == b"FAT" || &b[0x52..0x57] == b"FAT32")
}
fn foreign(b: &[u8]) -> Option<String> {
    match &b[3..11] {
        b"EXFAT   " => Some("exFAT".into()),
        b"NTFS    " => Some("NTFS".into()),
        _ => None,
    }
}

/// The volume the bootloader reads (its find_volume): sector 0 if that is a FAT boot sector, else the first of the
/// four MBR entries whose first sector is one. GPT, exFAT, NTFS and blank sticks are refused, as the radio would.
pub fn find_volume<D: Read + Seek>(d: &mut D) -> Result<Volume, Problem> {
    let size = d.seek(SeekFrom::End(0))?;
    let s0 = read_at(d, 0, SS as usize)?;
    if s0[510] != 0x55 || s0[511] != 0xAA {
        return Err(Problem::Blank);
    }
    if is_fat(&s0) {
        return volume(&s0, 0, size);
    }
    if let Some(w) = foreign(&s0) {
        return Err(Problem::NotFat(w));
    }
    let ents: Vec<(u8, u64, u64)> = (0..4).map(|i| (s0[0x1BE + 16 * i + 4], u32le(&s0, 0x1BE + 16 * i + 8) as u64, u32le(&s0, 0x1BE + 16 * i + 12) as u64)).collect();
    if ents.iter().any(|e| e.0 == 0xEE) {
        return Err(Problem::Gpt);
    }
    let mut first = None;
    for &(t, lba, len) in &ents {
        if t == 0 || lba == 0 {
            continue;
        }
        let b = read_at(d, lba * SS, SS as usize)?;
        if is_fat(&b) {
            let end = if len == 0 { size } else { size.min((lba + len) * SS) };
            return volume(&b, lba * SS, end);
        }
        first = first.or_else(|| foreign(&b));
    }
    Err(Problem::NotFat(first.unwrap_or_else(|| "no FAT file system".into())))
}

/// `end`: where its partition (or the drive) ends; a file system that claims more is refused.
fn volume(b: &[u8], start: u64, end: u64) -> Result<Volume, Problem> {
    let bps = u16le(b, 11);
    if bps != 512 {
        return Err(Problem::SectorSize(bps));
    }
    let spc = b[13] as u64;
    let (rsvd, nfats, root_ents) = (u16le(b, 14) as u64, b[16] as u64, u16le(b, 17) as u64);
    let total = if u16le(b, 19) != 0 { u16le(b, 19) } else { u32le(b, 32) } as u64;
    let fatsz = if u16le(b, 22) != 0 { u16le(b, 22) } else { u32le(b, 36) } as u64;
    if spc == 0 || spc & (spc - 1) != 0 || rsvd == 0 || !(1..=2).contains(&nfats) || fatsz == 0 || root_ents % 16 != 0 {
        return Err(Problem::Damaged("its boot sector has impossible values".into()));
    }
    let sys = rsvd + nfats * fatsz + root_ents * 32 / SS;
    if total <= sys {
        return Err(Problem::Damaged("it is smaller than its own tables".into()));
    }
    if start + total * SS > end {
        return Err(Problem::Damaged("its file system claims more space than its partition or the drive has".into()));
    }
    let nclst = (total - sys) / spc;
    let fat = if nclst <= 0xFF5 {
        return Err(Problem::Fat12);
    } else if nclst <= 0xFFF5 {
        Fat::Fat16
    } else {
        Fat::Fat32
    };
    let width = if fat == Fat::Fat32 { 4 } else { 2 };
    if fatsz * SS < (nclst + 2) * width || (fat == Fat::Fat32) != (root_ents == 0) {
        return Err(Problem::Damaged("its tables don't match its size".into()));
    }
    let fat_start = start + rsvd * SS;
    Ok(Volume {
        start,
        fat,
        spc,
        fat_start,
        fatsz,
        nfats,
        root_start: fat_start + nfats * fatsz * SS,
        root_ents,
        root_clus: if fat == Fat::Fat32 { u32le(b, 44) } else { 0 },
        data_start: start + sys * SS,
        nclst: nclst as u32,
        fsinfo: if fat == Fat::Fat32 { u16le(b, 48) as u64 } else { 0 },
    })
}

impl Volume {
    fn width(&self) -> u64 {
        if self.fat == Fat::Fat32 { 4 } else { 2 }
    }
    fn eoc(&self) -> u32 {
        if self.fat == Fat::Fat32 { 0x0FFF_FFFF } else { 0xFFFF }
    }
    fn is_end(&self, v: u32) -> bool {
        if self.fat == Fat::Fat32 { v >= 0x0FFF_FFF8 } else { v >= 0xFFF8 }
    }
    fn valid(&self, c: u32) -> bool {
        c >= 2 && c < self.nclst + 2
    }
    fn cbytes(&self) -> u64 {
        self.spc * SS
    }
    fn coff(&self, c: u32) -> u64 {
        self.data_start + (c as u64 - 2) * self.cbytes()
    }
    fn get<D: Read + Seek>(&self, d: &mut D, c: u32) -> Result<u32, Problem> {
        let b = read_at(d, self.fat_start + c as u64 * self.width(), self.width() as usize)?;
        Ok(if self.fat == Fat::Fat32 { u32le(&b, 0) & 0x0FFF_FFFF } else { u16le(&b, 0) })
    }
    /// Sets entry `c` in every copy of the FAT; FAT32 keeps the entry's top four bits.
    fn set<D: Read + Write + Seek>(&self, d: &mut D, c: u32, v: u32) -> Result<(), Problem> {
        for i in 0..self.nfats {
            let off = self.fat_start + i * self.fatsz * SS + c as u64 * self.width();
            if self.fat == Fat::Fat32 {
                let old = u32le(&read_at(d, off, 4)?, 0);
                write_at(d, off, &((old & 0xF000_0000) | (v & 0x0FFF_FFFF)).to_le_bytes())?;
            } else {
                write_at(d, off, &(v as u16).to_le_bytes())?;
            }
        }
        Ok(())
    }
    /// The clusters `bytes` take.
    fn clusters(&self, bytes: u64) -> usize {
        bytes.div_ceil(self.cbytes()) as usize
    }
    /// A cluster chain of at most `max` clusters: the stick may be made up, so a loop or an endless chain stops there.
    fn chain<D: Read + Seek>(&self, d: &mut D, first: u32, max: usize) -> Result<Vec<u32>, Problem> {
        let mut out = Vec::new();
        let mut c = first;
        while self.valid(c) {
            if out.len() >= max.min(self.nclst as usize) {
                return Err(Problem::Damaged("a cluster chain loops or is too long".into()));
            }
            out.push(c);
            c = self.get(d, c)?;
        }
        if c != 0 && !self.is_end(c) && !out.is_empty() {
            return Err(Problem::Damaged("a cluster chain points outside the volume".into()));
        }
        Ok(out)
    }
    /// The byte offsets of the root folder's blocks (the FAT16 root region, or the FAT32 root cluster chain).
    fn root_blocks<D: Read + Seek>(&self, d: &mut D) -> Result<Vec<(u64, usize)>, Problem> {
        if self.fat == Fat::Fat16 {
            return Ok(vec![(self.root_start, (self.root_ents * 32) as usize)]);
        }
        Ok(self.chain(d, self.root_clus, self.clusters(ROOT_MAX))?.into_iter().map(|c| (self.coff(c), self.cbytes() as usize)).collect())
    }
    /// The root entry named `name` (offset, first cluster, size, attributes) and the first free slot.
    #[allow(clippy::type_complexity)]
    fn lookup<D: Read + Seek>(&self, d: &mut D, name: &[u8; 11]) -> Result<(Option<(u64, u32, u32, u8)>, Option<u64>), Problem> {
        let mut free = None;
        for (off, len) in self.root_blocks(d)? {
            let blk = read_at(d, off, len)?;
            for (i, e) in blk.chunks(32).enumerate() {
                let at = off + i as u64 * 32;
                if e[0] == 0 {
                    return Ok((None, free.or(Some(at))));
                }
                if e[0] == 0xE5 {
                    free = free.or(Some(at));
                    continue;
                }
                if e[11] == 0x0F || e[11] & 0x08 != 0 || !e[..11].eq_ignore_ascii_case(name) {
                    continue;
                }
                let first = (u16le(e, 20) << 16 | u16le(e, 26)) & if self.fat == Fat::Fat32 { 0x0FFF_FFFF } else { 0xFFFF };
                return Ok((Some((at, first, u32le(e, 28), e[11])), free));
            }
        }
        Ok((None, free))
    }
}

/// `y-m-d h:m:s` in UTC as FAT's date and time words.
fn fat_time(secs: u64) -> (u16, u16) {
    let days = (secs / 86400) as i64;
    let s = secs % 86400;
    let z = days + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let day = doy - (153 * mp + 2) / 5 + 1;
    let month = if mp < 10 { mp + 3 } else { mp - 9 };
    let year = (yoe + era * 400 + if month <= 2 { 1 } else { 0 }).clamp(1980, 2107);
    let date = ((year - 1980) << 9 | month << 5 | day) as u16;
    let time = ((s / 3600) << 11 | (s % 3600 / 60) << 5 | (s % 60) / 2) as u16;
    (date, time)
}

/// Writes `data` as FW-NEW.BIN in the volume's root folder: data first, then the cluster chain in every FAT, then the
/// folder entry, and only then frees an older file's clusters, so a stick pulled part way keeps a consistent folder.
pub fn write_file<D: Read + Write + Seek>(d: &mut D, v: &Volume, data: &[u8], now: u64) -> Result<(), Problem> {
    let (old, free) = v.lookup(d, &NAME83)?;
    if let Some((_, _, _, attr)) = old {
        if attr & 0x10 != 0 {
            return Err(Problem::Full("The stick has a folder named FW-NEW.BIN in its top folder.".into()));
        }
    }
    let slot = match (old, free) {
        (Some((at, ..)), _) => at,
        (None, Some(at)) => at,
        (None, None) => return Err(Problem::Full("The stick's top folder is full.".into())),
    };
    let n = (data.len() as u64).div_ceil(v.cbytes()) as usize;
    let mut new = Vec::with_capacity(n);
    let per = 32768usize;
    let mut base = 2u64;
    while new.len() < n && base < v.nclst as u64 + 2 {
        let cnt = per.min((v.nclst as u64 + 2 - base) as usize);
        let blk = read_at(d, v.fat_start + base * v.width(), cnt * v.width() as usize)?;
        for i in 0..cnt {
            let e = if v.fat == Fat::Fat32 { u32le(&blk, i * 4) & 0x0FFF_FFFF } else { u16le(&blk, i * 2) };
            if e == 0 && new.len() < n {
                new.push((base + i as u64) as u32);
            }
        }
        base += cnt as u64;
    }
    if new.len() < n {
        return Err(Problem::Full("The stick has too little free space for the file.".into()));
    }
    for (i, &c) in new.iter().enumerate() {
        let lo = i * v.cbytes() as usize;
        let mut blk = data[lo..data.len().min(lo + v.cbytes() as usize)].to_vec();
        blk.resize(v.cbytes() as usize, 0);
        write_at(d, v.coff(c), &blk)?;
    }
    for (i, &c) in new.iter().enumerate() {
        v.set(d, c, new.get(i + 1).copied().unwrap_or(v.eoc()))?;
    }
    let first = new.first().copied().unwrap_or(0);
    let (date, time) = fat_time(now);
    let mut e = [0u8; 32];
    e[..11].copy_from_slice(&NAME83);
    e[11] = 0x20;
    e[14..16].copy_from_slice(&time.to_le_bytes());
    e[16..18].copy_from_slice(&date.to_le_bytes());
    e[18..20].copy_from_slice(&date.to_le_bytes());
    if v.fat == Fat::Fat32 {
        e[20..22].copy_from_slice(&((first >> 16) as u16).to_le_bytes());
    }
    e[22..24].copy_from_slice(&time.to_le_bytes());
    e[24..26].copy_from_slice(&date.to_le_bytes());
    e[26..28].copy_from_slice(&(first as u16).to_le_bytes());
    e[28..32].copy_from_slice(&(data.len() as u32).to_le_bytes());
    write_at(d, slot, &e)?;
    if let Some((_, old_first, ..)) = old {
        for c in v.chain(d, old_first, v.clusters(FILE_MAX))? {
            v.set(d, c, 0)?;
        }
    }
    if v.fat == Fat::Fat32 && v.fsinfo != 0 {
        let at = v.start + v.fsinfo * SS;
        let fs = read_at(d, at, SS as usize)?;
        if u32le(&fs, 0) == 0x4161_5252 && u32le(&fs, 484) == 0x6141_7272 {
            write_at(d, at + 488, &[0xFF; 8])?; // free count and next free: unknown, so readers count again
        }
    }
    d.flush()?;
    Ok(())
}

/// FW-NEW.BIN read from the volume's root folder through its cluster chain, as the bootloader reads it.
pub fn read_file<D: Read + Seek>(d: &mut D, v: &Volume) -> Result<Vec<u8>, Problem> {
    let Some((_, first, size, attr)) = v.lookup(d, &NAME83)?.0 else {
        return Err(Problem::Full("FW-NEW.BIN is not on the stick.".into()));
    };
    if attr & 0x10 != 0 {
        return Err(Problem::Full("FW-NEW.BIN on the stick is a folder.".into()));
    }
    let mut out = Vec::with_capacity(size as usize);
    for c in v.chain(d, first, v.clusters(FILE_MAX))? {
        let want = (size as usize - out.len()).min(v.cbytes() as usize);
        if want == 0 {
            break;
        }
        out.extend(read_at(d, v.coff(c), want)?);
    }
    if out.len() != size as usize {
        return Err(Problem::Damaged("FW-NEW.BIN is shorter than its folder entry says".into()));
    }
    Ok(out)
}

/// Writes the file, then reads it back through the reader `fresh` gives (on a stick: one past the page cache) and
/// compares.
pub fn write_and_verify<D: Read + Write + Seek, R: Read + Seek>(d: &mut D, file: &[u8], now: u64, fresh: impl FnOnce(&mut D) -> Result<R, Problem>) -> Result<Volume, Problem> {
    let v = find_volume(d)?;
    write_file(d, &v, file, now)?;
    let mut r = fresh(d)?;
    let v = find_volume(&mut r)?;
    if read_file(&mut r, &v)? != file {
        return Err(Problem::Io("the file read back from the stick differs from what was written".into()));
    }
    Ok(v)
}

/// Reads a file or drive in 4096-byte-aligned blocks into an aligned buffer, as an O_DIRECT descriptor needs.
#[cfg(unix)]
pub struct Aligned {
    f: std::fs::File,
    pos: u64,
    len: u64,
}
#[cfg(unix)]
impl Aligned {
    pub fn new(mut f: std::fs::File) -> std::io::Result<Self> {
        let len = f.seek(SeekFrom::End(0))?;
        Ok(Aligned { f, pos: 0, len })
    }
}
#[cfg(unix)]
impl Read for Aligned {
    fn read(&mut self, out: &mut [u8]) -> std::io::Result<usize> {
        use std::os::unix::fs::FileExt;
        const A: u64 = 4096;
        if out.is_empty() || self.pos >= self.len {
            return Ok(0);
        }
        let want = (out.len() as u64).min(self.len - self.pos).min(1 << 20);
        let start = self.pos / A * A;
        let n = ((self.pos + want).div_ceil(A) * A - start) as usize;
        let mut raw = vec![0u8; n + A as usize];
        let at = raw.as_ptr().align_offset(A as usize);
        let buf = &mut raw[at..at + n];
        let mut got = 0;
        while got < n {
            let k = self.f.read_at(&mut buf[got..], start + got as u64)?;
            if k == 0 {
                break;
            }
            got += k;
        }
        let skip = (self.pos - start) as usize;
        if got <= skip {
            return Ok(0);
        }
        let k = (got - skip).min(want as usize);
        out[..k].copy_from_slice(&buf[skip..skip + k]);
        self.pos += k as u64;
        Ok(k)
    }
}
#[cfg(unix)]
impl Seek for Aligned {
    fn seek(&mut self, to: SeekFrom) -> std::io::Result<u64> {
        let n = match to {
            SeekFrom::Start(n) => n as i128,
            SeekFrom::End(k) => self.len as i128 + k as i128,
            SeekFrom::Current(k) => self.pos as i128 + k as i128,
        };
        if n < 0 {
            return Err(std::io::Error::new(std::io::ErrorKind::InvalidInput, "seek before the start"));
        }
        self.pos = n as u64;
        Ok(self.pos)
    }
}

/// The drive the page showed, from a fresh listing: only if `same` still picks it and its plan is still `want`.
pub fn choose(drives: Vec<Drive>, same: impl Fn(&Drive) -> bool, want: &str) -> Result<Drive, String> {
    let d = drives
        .into_iter()
        .find(|d| same(d))
        .ok_or_else(|| "That drive is gone or has changed (another stick, or a new layout). Nothing was changed: look for USB sticks again and pick it again.".to_string())?;
    let p = plan(&d);
    if p.action != want {
        return Err(format!("The drive's layout changed ({}). Nothing was changed: look for USB sticks again.", p.layout));
    }
    Ok(d)
}

/// The device number as lsblk shows it (MAJ:MIN), from an fstat st_rdev (glibc's encoding).
pub fn dev_majmin(r: u64) -> String {
    let major = ((r >> 8) & 0xfff) | ((r >> 32) & 0xffff_f000);
    let minor = (r & 0xff) | ((r >> 12) & 0xffff_ff00);
    format!("{major}:{minor}")
}

/// What an opened descriptor reaches: its device number (fstat) and size (seek to the end).
#[derive(Debug, Clone, PartialEq)]
pub struct Opened {
    pub majmin: String,
    pub size: u64,
}

/// After udisks2 opened the drive (and any password window it showed): the descriptor must reach the drive checked
/// last, by device number and size, and a listing made after the open must show that same drive (path, model, size,
/// serial, WWN) at that number, with nothing mounted. Another stick plugged in its place while the window was up is
/// refused here, before anything is written.
pub fn same_device(checked: &Drive, opened: &Opened, fresh: &[Drive]) -> Result<(), String> {
    let ok = !checked.majmin.is_empty()
        && opened.majmin == checked.majmin
        && opened.size == checked.size
        && fresh.iter().any(|d| d.majmin == opened.majmin && d.ident == checked.ident && d.mounted.is_empty());
    if ok {
        Ok(())
    } else {
        Err("The drive opened is not the one checked (another stick in its place?), or it was mounted again. Nothing was written: look for USB sticks again.".into())
    }
}

/// A step after the format failed: the stick is erased already, so the answer says so, never "Nothing was changed".
pub fn formatted_but(why: &str) -> String {
    let why = why.find(" Nothing was").map_or(why, |i| &why[..i]);
    format!("The stick was formatted, so everything that was on it is erased, but FW-NEW.bin is not on it yet: {why} Look for USB sticks again and write it.")
}

/// Seconds since 1970, for the confirmation's age and the file's date.
pub fn now_secs() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|t| t.as_secs()).unwrap_or(0)
}

/// How long a format confirmation stays good, in seconds.
pub const CONFIRM_SECS: u64 = 300;

/// The format confirmation the person gave in the app's own dialog (`confirm_format`): one at a time, for one drive
/// (its key), used once. A format needs it (`allow_format`), so no call to stick_make formats without that click.
#[derive(Default)]
pub struct Confirm {
    held: std::sync::Mutex<Option<(String, String, u64)>>,
    asking: std::sync::atomic::AtomicBool,
}

impl Confirm {
    /// A new confirmation for `key`; an older one is dropped.
    pub fn issue(&self, key: &str, token: String, now: u64) -> String {
        *self.held.lock().unwrap_or_else(|e| e.into_inner()) = Some((token.clone(), key.to_string(), now));
        token
    }
    /// The token must be the last one issued, for this key, and under CONFIRM_SECS old. Right or wrong, it is used up.
    fn take(&self, token: Option<&str>, key: &str, now: u64) -> Result<(), String> {
        let held = self.held.lock().unwrap_or_else(|e| e.into_inner()).take();
        match (held, token) {
            (Some((t, k, at)), Some(given)) if !t.is_empty() && t == given && k == key && now >= at && now - at <= CONFIRM_SECS => Ok(()),
            _ => Err("The format wasn't confirmed for this drive, or the confirmation is too old. Nothing was changed: press the button again and confirm.".into()),
        }
    }
}

/// What the person did with the app's own format dialog, which the page can't open, answer or skip.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Answer {
    Erase,
    Leave,
    /// The dialog went away without a result.
    Closed,
    /// No answer within ASK_SECS; the dialog may still be on screen, and a click there then does nothing.
    TimedOut,
}

/// The app's own dialog before a format (main.rs: the dialog plugin). A trait, so tests can answer it.
pub trait Ask {
    fn ask(&self, title: &str, text: &str) -> Answer;
}

/// How long the format dialog waits for an answer, in seconds.
pub const ASK_SECS: u64 = 120;
pub const ASK_TITLE: &str = "Erase this USB drive?";
pub const ASK_ERASE: &str = "Erase and format";
pub const ASK_LEAVE: &str = "Leave it";

/// The size as the page shows it (stick.js sizeText).
fn size_text(b: u64) -> String {
    if b >= 1_000_000_000 {
        format!("{:.1} GB", b as f64 / 1e9)
    } else if b >= 1_000_000 {
        format!("{} MB", (b as f64 / 1e6).round())
    } else {
        format!("{b} bytes")
    }
}

/// The dialog's text: the drive by model, size, serial and device, and that the format erases it.
pub fn ask_text(d: &Drive) -> String {
    let serial = if d.serial.is_empty() { "no serial number shown".to_string() } else { format!("serial {}", d.serial) };
    format!(
        "Everything on this drive will be erased:\n\n{} ({}, {}, {})\nNow: {}\n\nThe format deletes all of it, and that can't be undone. Then the firmware is written to it.",
        d.model,
        size_text(d.size),
        serial,
        d.path,
        plan(d).layout
    )
}

/// One format dialog at a time; the flag drops with this.
struct Asking<'a>(&'a std::sync::atomic::AtomicBool);
impl Drop for Asking<'_> {
    fn drop(&mut self) {
        self.0.store(false, std::sync::atomic::Ordering::SeqCst);
    }
}

/// stick_confirm: the drive must be listed with that key and a "format" plan, before the dialog and again after it;
/// only the Erase click there issues the token. Any older confirmation is dropped first, so a refusal leaves none.
pub fn confirm_format(
    c: &Confirm,
    list: impl Fn() -> Result<Vec<Drive>, String>,
    key: &str,
    ask: &dyn Ask,
    token: impl FnOnce() -> Result<String, String>,
    now: impl FnOnce() -> u64,
) -> Result<String, String> {
    use std::sync::atomic::Ordering;
    if c.asking.swap(true, Ordering::SeqCst) {
        return Err("The app is already asking about a format: answer its window first.".into());
    }
    let _one = Asking(&c.asking);
    *c.held.lock().unwrap_or_else(|e| e.into_inner()) = None;
    let d = choose(list()?, |x| x.key == key, "format")?;
    match ask.ask(ASK_TITLE, &ask_text(&d)) {
        Answer::Erase => {}
        Answer::Leave | Answer::Closed => return Err("Nothing was changed: the format wasn't confirmed.".into()),
        Answer::TimedOut => {
            return Err(format!("Nothing was changed: the app's question had no answer in {ASK_SECS} s. Close it, then press the button again."));
        }
    }
    choose(list()?, |x| x.key == key, "format")?;
    Ok(c.issue(key, token()?, now()))
}

/// stick_make's gate: a write goes on (and leaves a confirmation alone); a format only with this drive's confirmation.
pub fn allow_format(c: &Confirm, format: bool, token: Option<&str>, key: &str, now: u64) -> Result<(), String> {
    if format {
        c.take(token, key, now)
    } else {
        Ok(())
    }
}

#[cfg(test)]
#[path = "stick_tests.rs"]
mod tests;

// ---- the stick itself (Linux: lsblk and udisks2) ----

#[cfg(target_os = "linux")]
pub mod device {
    use super::*;
    use std::collections::HashMap;
    use std::io::{Read, Seek, SeekFrom};
    use std::process::{Command, Stdio};
    use zbus::zvariant::{OwnedFd, Value as ZValue};

    pub fn list() -> Result<Vec<Drive>, String> {
        let mtab = std::fs::read_to_string("/proc/self/mounts").map_err(|e| format!("could not read the mounts: {e}"))?;
        let mut last = String::new();
        for cols in LSBLK_COLS {
            match Command::new("lsblk").args(["-J", "-b", "-o", cols]).stdin(Stdio::null()).output() {
                Ok(o) if o.status.success() => return usb_drives_with(&String::from_utf8_lossy(&o.stdout), &proc_mounts(&mtab)),
                Ok(o) => last = String::from_utf8_lossy(&o.stderr).trim().to_string(),
                Err(e) => last = e.to_string(),
            }
        }
        Err(format!("could not list drives: {last}"))
    }

    fn call<B, R>(name: &str, iface: &str, method: &str, body: &B) -> Result<R, String>
    where
        B: serde::Serialize + zbus::zvariant::DynamicType,
        R: for<'d> zbus::zvariant::DynamicDeserialize<'d>,
    {
        if !plain_name(name) {
            return Err("not a drive name".into());
        }
        let conn = zbus::blocking::Connection::system().map_err(|e| format!("udisks2 is not reachable: {e}"))?;
        let path = format!("/org/freedesktop/UDisks2/block_devices/{name}");
        let p = zbus::blocking::Proxy::new(&conn, "org.freedesktop.UDisks2", path.as_str(), iface).map_err(|e| e.to_string())?;
        p.call_with_flags::<_, B, R>(method, zbus::proxy::MethodFlags::AllowInteractiveAuth.into(), body)
            .map_err(|e| format!("{method} failed: {e}"))?
            .ok_or_else(|| format!("{method} gave no answer"))
    }

    fn unmount_all(d: &Drive) -> Result<(), String> {
        for (name, _) in &d.mounted {
            let opts: HashMap<&str, ZValue> = HashMap::new();
            call::<_, ()>(name, "org.freedesktop.UDisks2.Filesystem", "Unmount", &(opts,))?;
        }
        Ok(())
    }

    /// The whole drive, opened read-write through udisks2 (the desktop's own password window, at most once). `excl`:
    /// O_EXCL, so no automounter can mount it while the app writes; off for the descriptor held across a format, as
    /// mkfs.vfat opens the drive exclusively itself.
    fn open(d: &Drive, excl: bool) -> Result<std::fs::File, String> {
        let mut opts: HashMap<&str, ZValue> = HashMap::new();
        let flags = if excl { libc::O_EXCL | libc::O_CLOEXEC } else { libc::O_CLOEXEC };
        opts.insert("flags", ZValue::from(flags));
        let fd: OwnedFd = call(&d.name, "org.freedesktop.UDisks2.Block", "OpenDevice", &("rw", opts))?;
        Ok(std::fs::File::from(std::os::fd::OwnedFd::from(fd)))
    }

    /// FAT on the whole drive, no partition table (udisks2 runs mkfs.vfat; FAT32 on drives over 512 MB).
    fn format(d: &Drive) -> Result<(), String> {
        let mut opts: HashMap<&str, ZValue> = HashMap::new();
        opts.insert("label", ZValue::from("OPENPMR"));
        call::<_, ()>(&d.name, "org.freedesktop.UDisks2.Block", "Format", &("vfat", opts))
    }

    /// A random one-time token for a format confirmation (16 bytes from the kernel, as hex).
    pub fn token() -> Result<String, String> {
        let mut b = [0u8; 16];
        std::fs::File::open("/dev/urandom").and_then(|mut f| f.read_exact(&mut b)).map_err(|e| format!("could not make a confirmation: {e}"))?;
        Ok(b.iter().map(|x| format!("{x:02x}")).collect())
    }

    /// The device number and size an opened descriptor reaches.
    fn opened(f: &std::fs::File) -> Result<Opened, String> {
        use std::os::unix::fs::MetadataExt;
        let rdev = f.metadata().map_err(|e| format!("could not read the opened drive: {e}"))?.rdev();
        let mut g: &std::fs::File = f;
        let size = g.seek(SeekFrom::End(0)).and_then(|n| g.seek(SeekFrom::Start(0)).map(|_| n)).map_err(|e| format!("could not read the opened drive: {e}"))?;
        Ok(Opened { majmin: dev_majmin(rdev), size })
    }

    /// After the format: the descriptor opened before it still reads its drive past the cache (a drive pulled out
    /// answers no more), and the one opened now has its number and size and reads the same first block. So the format
    /// and the write both reached the drive checked before the format, even a stick with no serial number.
    fn alive_same(held: &std::fs::File, f: &std::fs::File) -> Result<(), String> {
        use std::os::fd::AsRawFd;
        let gone = "The drive opened before the format no longer answers (pulled out?), so the format may have reached a drive plugged in its place: check your USB drives.";
        let (a, b) = (opened(held)?, opened(f)?);
        if a != b {
            return Err(gone.into());
        }
        let fd = held.as_raw_fd();
        // SAFETY: reads and sets the status flags of a descriptor we own
        let ok = unsafe {
            let fl = libc::fcntl(fd, libc::F_GETFL);
            fl >= 0 && libc::fcntl(fd, libc::F_SETFL, fl | libc::O_DIRECT) == 0
        };
        let mut first = vec![0u8; 4096];
        let direct = ok && held.try_clone().and_then(Aligned::new).and_then(|mut r| r.read_exact(&mut first)).is_ok();
        if !direct {
            return Err(gone.into());
        }
        let mut now = vec![0u8; 4096];
        let mut g: &std::fs::File = f;
        g.seek(SeekFrom::Start(0)).and_then(|_| g.read_exact(&mut now)).map_err(|e| format!("could not read the stick: {e}"))?;
        g.seek(SeekFrom::Start(0)).map_err(|e| format!("could not read the stick: {e}"))?;
        if first != now {
            return Err(gone.into());
        }
        Ok(())
    }

    /// After the format, the drive as formatted: listed with the same path, model, size, serial and WWN and a "write"
    /// plan, unmounted, opened exclusively, and the same drive as the descriptor held across the format.
    fn after_format(d: &Drive, held: &std::fs::File) -> Result<std::fs::File, String> {
        let same = |x: &Drive| x.ident == d.ident;
        let n = choose(list()?, same, "write")?;
        unmount_all(&n)?;
        let n = choose(list()?, same, "write")?;
        let f = open(&n, true)?;
        same_device(&n, &opened(&f)?, &list()?)?;
        alive_same(held, &f)?;
        Ok(f)
    }

    /// Formats first when the page asked (stick_make checked its confirmation), then writes FW-NEW.BIN and reads it
    /// back from the stick past the page cache. The drive must still be listed with the key the page showed and the
    /// same plan right before the unmount and the open; the opened descriptor must reach that drive (`same_device`,
    /// after any password window), and the format goes only to the drive that descriptor holds (`alive_same`).
    pub fn make(key: &str, file: &[u8], do_format: bool) -> Result<String, String> {
        let want = if do_format { "format" } else { "write" };
        let d = choose(list()?, |x| x.key == key, want)?;
        unmount_all(&d)?;
        let d = choose(list()?, |x| x.key == key, want)?;
        let mut f = open(&d, !do_format)?;
        same_device(&d, &opened(&f)?, &list()?)?;
        if do_format {
            let held = f;
            format(&d)?;
            f = after_format(&d, &held).map_err(|e| formatted_but(&e))?;
        }
        let wrote = write(&mut f, file);
        let fat = if do_format { wrote.map_err(|e| formatted_but(&e))? } else { wrote? };
        let kind = if fat == Fat::Fat32 { "FAT32" } else { "FAT16" };
        Ok(format!("FW-NEW.bin written to the {kind} volume of {} and read back the same ({} bytes).", d.model, file.len()))
    }

    /// FW-NEW.BIN onto the opened drive, read back past the page cache; which FAT the stick holds.
    fn write(f: &mut std::fs::File, file: &[u8]) -> Result<Fat, String> {
        let now = now_secs();
        let v = write_and_verify(f, file, now, |f| {
            f.sync_all()?;
            // O_DIRECT for the read-back: posix_fadvise is only advice, and BLKFLSBUF needs CAP_SYS_ADMIN
            use std::os::fd::AsRawFd;
            let fd = f.as_raw_fd();
            // SAFETY: reads and sets the status flags of a descriptor we own
            let ok = unsafe {
                let fl = libc::fcntl(fd, libc::F_GETFL);
                fl >= 0 && libc::fcntl(fd, libc::F_SETFL, fl | libc::O_DIRECT) == 0
            };
            if !ok {
                return Err(Problem::Io("could not read the stick past the cache (O_DIRECT)".into()));
            }
            Ok(Aligned::new(f.try_clone()?)?)
        })
        .map_err(|p| p.text())?;
        f.sync_all().map_err(|e| e.to_string())?;
        Ok(v.fat)
    }
}
