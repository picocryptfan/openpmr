// stick.rs on disk image files made with mkfs.fat (no root, no device) and on lsblk lists shaped as util-linux 2.42
// prints them (`lsblk -J -b -o ...`), with older lsblk's "0"/"1" strings too. Checked with fsck.fat when present.
use super::*;
use std::fs::{self, File, OpenOptions};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

struct Img(PathBuf);
impl Drop for Img {
    fn drop(&mut self) {
        let _ = fs::remove_file(&self.0);
    }
}

fn img(tag: &str, mib: u64) -> Img {
    let p = std::env::temp_dir().join(format!("openpmr-stick-{}-{tag}.img", std::process::id()));
    File::create(&p).unwrap().set_len(mib << 20).unwrap();
    Img(p)
}
fn mkfs(p: &Path, args: &[&str]) {
    let ok = Command::new("mkfs.fat").args(args).arg(p).stdin(Stdio::null()).stdout(Stdio::null()).status().expect("mkfs.fat (dosfstools) is needed for these tests");
    assert!(ok.success(), "mkfs.fat {args:?} failed");
}
fn open(p: &Path) -> File {
    OpenOptions::new().read(true).write(true).open(p).unwrap()
}
/// fsck.fat's verdict on the image (exit 0: clean) and its file list; None when dosfstools has no fsck.fat.
fn fsck(p: &Path) -> Option<(bool, String)> {
    let o = Command::new("fsck.fat").args(["-n", "-l"]).arg(p).stdin(Stdio::null()).output().ok()?;
    Some((o.status.success(), String::from_utf8_lossy(&o.stdout).to_string()))
}
/// A firmware image the bootloader would start, `len` bytes, its body a pattern seeded by `seed`.
fn firmware(len: usize, seed: u8) -> Vec<u8> {
    let mut b: Vec<u8> = (0..len).map(|i| (i as u8).wrapping_mul(31).wrapping_add(seed)).collect();
    b[..8].copy_from_slice(&[0x00, 0x00, 0x08, 0x24, 0x01, 0x03, 0x02, 0x08]); // sp 0x24080000, reset 0x08020301
    b
}
fn used(f: &mut File, v: &Volume) -> usize {
    (2..v.nclst + 2).filter(|&c| v.get(f, c).unwrap() != 0).count()
}
fn none(f: &mut File) -> Result<File, Problem> {
    Ok(f.try_clone()?)
}

#[test]
fn a_cut_file_is_refused_and_one_with_no_record_is_judged_as_before() {
    const LEN: usize = 0xE0000 + 0x49000;
    let mut img = vec![0x5Au8; LEN];
    let base = 0x0802_0000u32;
    img[0..4].copy_from_slice(&0x2408_0000u32.to_le_bytes());
    img[4..8].copy_from_slice(&(base + 0x301).to_le_bytes());
    let plain = img.clone();
    img[0x298..0x2A0].copy_from_slice(b"OPMIMSUM");
    for (k, v) in [base, base + 0x80000, 0x0810_0000, base + LEN as u32].iter().enumerate() {
        img[0x2A0 + 4 * k..0x2A4 + 4 * k].copy_from_slice(&v.to_le_bytes());
    }
    assert!(update_file(&img).is_ok());
    for short in [1, 32, 0x20000, LEN / 2] {
        let errs = update_file(&img[..LEN - short]).unwrap_err();
        assert!(errs[0].starts_with("the download is incomplete"), "short by {short}: {errs:?}");
        assert!(update_file(&plain[..LEN - short]).is_ok(), "no record, short by {short}");
    }
}

#[test]
fn update_file_pads_and_refuses_as_make_update_py() {
    let f = update_file(&firmware(300_010, 1)).unwrap();
    assert_eq!(f.len(), 300_032);
    assert!(f[300_010..].iter().all(|&b| b == 0xFF));
    for name in ["CRASH", "UNKNOWN BOARD", "VUHF BENCH", "DEV BIAS"] {
        assert!(test_images().any(|(t, _)| t == format!("PMR171 {name} TEST IMAGE")), "{name} is on the list");
    }
    for (text, what) in test_images() {
        let mut img = firmware(4096, 1);
        img[2001..2001 + text.len()].copy_from_slice(text.as_bytes());
        assert_eq!(update_file(&img).unwrap_err(), [format!("this is {what}")]);
        img[2001] = b'p';
        assert!(update_file(&img).is_ok(), "{text} broken: taken");
    }
    let mut bad = firmware(1024, 1);
    bad[3] = 0x20; // sp 0x20080000
    assert!(update_file(&bad).unwrap_err()[0].contains("stack pointer"));
    let mut even = firmware(1024, 1);
    even[4] = 0x00;
    assert!(update_file(&even).unwrap_err()[0].contains("Thumb"));
    assert!(update_file(&firmware(0x16_0001, 1)).unwrap_err().iter().any(|e| e.contains("past sector 11")));
    assert!(update_file(&[0; 4]).is_err());
}

#[test]
fn fat32_image_gets_the_file_and_reads_back_the_same() {
    let i = img("fat32", 40);
    mkfs(&i.0, &["-F", "32", "-s", "1", "-I", "-n", "OPENPMR"]);
    let mut f = open(&i.0);
    let file = update_file(&firmware(300_010, 7)).unwrap();
    let v = write_and_verify(&mut f, &file, 1_797_811_200, none).unwrap();
    assert_eq!(v.fat, Fat::Fat32);
    assert_eq!(read_file(&mut f, &v).unwrap(), file);
    assert_eq!(used(&mut f, &v), 1 + file.len().div_ceil(512)); // the root folder's cluster and the file's
    // a second write replaces the file and frees the first one's clusters
    let file2 = update_file(&firmware(200_000, 9)).unwrap();
    write_and_verify(&mut f, &file2, 1_797_811_200, none).unwrap();
    assert_eq!(read_file(&mut f, &v).unwrap(), file2);
    assert_eq!(used(&mut f, &v), 1 + file2.len().div_ceil(512));
    drop(f);
    if let Some((clean, list)) = fsck(&i.0) {
        assert!(clean, "fsck.fat found errors:\n{list}");
        assert!(list.contains("FW-NEW.BIN"), "fsck.fat does not list the file:\n{list}");
    }
}

/// An image that counts its reads, and gives up long before a runaway chain has been followed.
struct Counted(File, usize);
impl Read for Counted {
    fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> {
        self.1 += 1;
        self.0.read(b)
    }
}
impl Seek for Counted {
    fn seek(&mut self, to: SeekFrom) -> std::io::Result<u64> {
        self.0.seek(to)
    }
}

#[test]
fn a_folder_or_file_chain_stops_at_fat32s_own_limits() {
    let i = img("chains", 40);
    mkfs(&i.0, &["-F", "32", "-s", "1", "-I"]);
    let mut f = open(&i.0);
    let v = find_volume(&mut f).unwrap();
    // FAT32: a folder of 65,536 entries of 32 bytes, a file of 4 GiB less a byte
    assert_eq!((v.clusters(ROOT_MAX), v.clusters(FILE_MAX)), (4096, 8_388_608));
    let looped = |r: Result<Vec<u32>, Problem>| matches!(r, Err(Problem::Damaged(_)));
    // the root folder's chain points at itself, then runs in a ring
    for ring in [1u32, 7] {
        for c in 0..ring {
            v.set(&mut f, v.root_clus + c, v.root_clus + (c + 1) % ring).unwrap();
        }
        let mut n = Counted(open(&i.0), 0);
        assert!(matches!(v.lookup(&mut n, &NAME83), Err(Problem::Damaged(_))));
        assert!(n.1 <= 4200, "a ring of {ring}: {} reads", n.1);
        assert!(matches!(read_file(&mut f, &v), Err(Problem::Damaged(_))));
    }
    // a chain with no loop: the longest folder FAT32 allows is taken, one cluster more is refused
    for (len, ok) in [(4096u32, true), (4097, false)] {
        for c in 0..len {
            v.set(&mut f, v.root_clus + c, if c + 1 == len { 0x0FFF_FFFF } else { v.root_clus + c + 1 }).unwrap();
        }
        assert_eq!(v.root_blocks(&mut f).is_ok(), ok, "a root folder of {len} clusters");
    }
    // the same for a file: a limit of its own, and never more clusters than the volume has
    assert_eq!(v.chain(&mut f, v.root_clus, 4097).unwrap().len(), 4097);
    assert!(looped(v.chain(&mut f, v.root_clus, 4096)));
    v.set(&mut f, v.root_clus, v.root_clus).unwrap();
    assert!(looped(v.chain(&mut f, v.root_clus, v.clusters(FILE_MAX))));
}

#[test]
fn fat16_and_a_dos_partition_get_the_file() {
    let i = img("fat16", 16);
    mkfs(&i.0, &["-F", "16", "-I"]);
    let file = update_file(&firmware(150_000, 3)).unwrap();
    assert_eq!(write_and_verify(&mut open(&i.0), &file, 0, none).unwrap().fat, Fat::Fat16);
    if let Some((clean, list)) = fsck(&i.0) {
        assert!(clean && list.contains("FW-NEW.BIN"), "{list}");
    }
    // the same volume as partition 1 of an MBR stick, starting at sector 2048
    let part = fs::read(&i.0).unwrap();
    let whole = img("mbr", 18);
    let mut w = open(&whole.0);
    let mut mbr = [0u8; 512];
    mbr[0x1BE + 4] = 0x0E;
    mbr[0x1BE + 8..0x1BE + 12].copy_from_slice(&2048u32.to_le_bytes());
    mbr[0x1BE + 12..0x1BE + 16].copy_from_slice(&((part.len() / 512) as u32).to_le_bytes());
    mbr[510] = 0x55;
    mbr[511] = 0xAA;
    write_at(&mut w, 0, &mbr).unwrap();
    write_at(&mut w, 2048 * 512, &part).unwrap();
    let v = find_volume(&mut w).unwrap();
    assert_eq!(v.start, 2048 * 512);
    assert_eq!(read_file(&mut w, &v).unwrap(), file);
    let file2 = update_file(&firmware(90_000, 5)).unwrap();
    write_and_verify(&mut w, &file2, 0, none).unwrap();
    assert_eq!(read_at(&mut w, 0, 512).unwrap(), mbr.to_vec()); // the table itself is left alone
}

#[test]
fn wrong_layouts_are_refused_and_left_untouched() {
    let file = update_file(&firmware(4096, 1)).unwrap();
    let refuse = |tag: &str, setup: &dyn Fn(&Path)| -> Problem {
        let i = img(tag, 40);
        setup(&i.0);
        let before = fs::read(&i.0).unwrap();
        let p = write_and_verify(&mut open(&i.0), &file, 0, none).unwrap_err();
        assert_eq!(fs::read(&i.0).unwrap(), before, "{tag}: a refused stick was changed");
        assert!(p.format_helps(), "{tag}: {p:?}");
        p
    };
    assert_eq!(refuse("blank", &|_| {}), Problem::Blank);
    let sector = |b: [(usize, &'static [u8]); 2]| {
        move |p: &Path| {
            let mut s = [0u8; 512];
            for (o, v) in b {
                s[o..o + v.len()].copy_from_slice(v);
            }
            s[510] = 0x55;
            s[511] = 0xAA;
            write_at(&mut open(p), 0, &s).unwrap();
        }
    };
    assert_eq!(refuse("gpt", &sector([(0x1BE + 4, &[0xEE]), (0x1BE + 8, &[1])])), Problem::Gpt);
    assert_eq!(refuse("exfat", &sector([(0, &[0xEB, 0x76, 0x90]), (3, b"EXFAT   ")])), Problem::NotFat("exFAT".into()));
    assert_eq!(refuse("ntfs", &sector([(0, &[0xEB, 0x52, 0x90]), (3, b"NTFS    ")])), Problem::NotFat("NTFS".into()));
    assert_eq!(refuse("s4096", &|p| mkfs(p, &["-S", "4096", "-I"])), Problem::SectorSize(4096));
    assert_eq!(refuse("fat12", &|p| { open(p).set_len(2 << 20).unwrap(); mkfs(p, &["-F", "12", "-I"]) }), Problem::Fat12);
}

const LSBLK: &str = r#"{"blockdevices": [
 {"name":"nvme0n1","path":"/dev/nvme0n1","type":"disk","tran":"nvme","rm":false,"hotplug":false,"ro":false,"size":1000204886016,"log-sec":512,"vendor":null,"model":"Internal SSD","fstype":null,"fsver":null,"pttype":"gpt","mountpoints":[null],
  "children":[{"name":"nvme0n1p1","path":"/dev/nvme0n1p1","type":"part","fstype":"vfat","fsver":"FAT32","mountpoints":["/boot"]},
              {"name":"nvme0n1p2","path":"/dev/nvme0n1p2","type":"part","fstype":"ext4","fsver":"1.0","mountpoints":["/"]}]},
 {"name":"sda","path":"/dev/sda","type":"disk","tran":"sata","rm":false,"hotplug":false,"ro":false,"size":500107862016,"log-sec":512,"vendor":"ATA     ","model":"Data disk","fstype":"vfat","fsver":"FAT32","pttype":null,"mountpoints":[null]},
 {"name":"sdb","path":"/dev/sdb","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":8004304896,"log-sec":512,"hctl":"6:0:0:0","vendor":"Generic ","model":"Flash Disk","fstype":null,"fsver":null,"pttype":"dos","mountpoints":[null],
  "children":[{"name":"sdb1","path":"/dev/sdb1","type":"part","fstype":"vfat","fsver":"FAT32","mountpoints":["/run/media/user/STICK"]}]},
 {"name":"sdc","path":"/dev/sdc","type":"disk","tran":"usb","rm":false,"hotplug":true,"ro":false,"size":256060514304,"log-sec":512,"vendor":"Samsung ","model":"Portable SSD","fstype":null,"fsver":null,"pttype":"gpt","mountpoints":[null],
  "children":[{"name":"sdc1","path":"/dev/sdc1","type":"part","fstype":"ext4","fsver":"1.0","mountpoints":["/"]}]},
 {"name":"sdd","path":"/dev/sdd","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":64023257088,"log-sec":512,"hctl":"7:0:0:0","vendor":"SanDisk ","model":"Ultra","fstype":null,"fsver":null,"pttype":"dos","mountpoints":[null],
  "children":[{"name":"sdd1","path":"/dev/sdd1","type":"part","fstype":"exfat","fsver":"1.0","mountpoints":[null]}]},
 {"name":"sde","path":"/dev/sde","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":0,"log-sec":512,"vendor":"Generic ","model":"SD Reader","fstype":null,"fsver":null,"pttype":null,"mountpoints":[null]},
 {"name":"sdf","path":"/dev/sdf","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":true,"size":4004304896,"log-sec":512,"vendor":"Kingston","model":"Locked","fstype":"vfat","fsver":"FAT32","pttype":null,"mountpoints":[null]},
 {"name":"sdg","path":"/dev/sdg","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":4004304896,"log-sec":512,"vendor":"Generic ","model":"Home disk","fstype":"ext4","fsver":"1.0","pttype":null,"mountpoints":["/home"]},
 {"name":"sdh","path":"/dev/sdh","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":2000398934016,"log-sec":4096,"hctl":"8:0:0:0","vendor":"WD      ","model":"Big disk","fstype":null,"fsver":null,"pttype":"gpt","mountpoints":[null],"children":[]},
 {"name":"sr0","path":"/dev/sr0","type":"rom","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":1073741312,"log-sec":2048,"vendor":"HL-DT-ST","model":"DVD","fstype":null,"fsver":null,"pttype":null,"mountpoints":[null]},
 {"name":"mmcblk0","path":"/dev/mmcblk0","type":"disk","tran":null,"rm":true,"hotplug":false,"ro":false,"size":31914983424,"log-sec":512,"vendor":null,"model":null,"fstype":"vfat","fsver":"FAT32","pttype":null,"mountpoints":[null]},
 {"name":"loop0","path":"/dev/loop0","type":"loop","tran":null,"rm":false,"hotplug":false,"ro":false,"size":104857600,"log-sec":512,"vendor":null,"model":null,"fstype":"vfat","fsver":"FAT32","pttype":null,"mountpoints":[null]},
 {"name":"zram0","path":"/dev/zram0","type":"disk","tran":null,"rm":false,"hotplug":false,"ro":false,"size":8589934592,"log-sec":4096,"vendor":null,"model":null,"fstype":"swap","fsver":"1","pttype":null,"mountpoints":["[SWAP]"]}
]}"#;

#[test]
fn only_removable_usb_drives_not_in_system_use_are_listed() {
    let d = usb_drives(LSBLK).unwrap();
    let names: Vec<&str> = d.iter().map(|x| x.name.as_str()).collect();
    assert_eq!(names, ["sdb", "sdd", "sdh"]); // never nvme0n1, sda, sdc (/ on it), sde (empty), sdf (read-only), sdg (/home), sr0, mmcblk0, loop0, zram0
    assert_eq!(d[0].model, "Generic Flash Disk");
    assert_eq!(d[0].mounted, vec![("sdb1".to_string(), "/run/media/user/STICK".to_string())]);
    assert_eq!(plan(&d[0]), Plan { action: "write".into(), layout: "FAT32 on partition 1".into(), why: "".into() });
    assert_eq!(plan(&d[1]).action, "format");
    assert_eq!(plan(&d[1]).layout, "exfat on partition 1");
    assert_eq!(plan(&d[2]).action, "never");
    // older lsblk: "0"/"1" strings, numbers as text, one MOUNTPOINT
    let old = r#"{"blockdevices":[
      {"name":"sdb","type":"disk","tran":"usb","rm":"1","hotplug":"1","ro":"0","size":"1006632960","log-sec":"512","hctl":"6:0:0:0","vendor":"","model":"","fstype":"vfat","fsver":"FAT32","pttype":"","mountpoint":null},
      {"name":"sdc","type":"disk","tran":"usb","rm":"0","hotplug":"0","ro":"0","size":"1006632960","log-sec":"512","model":"Fixed","fstype":"vfat","mountpoint":null},
      {"name":"sdd","type":"disk","tran":"usb","rm":"1","hotplug":"1","ro":"0","size":"1006632960","log-sec":"512","model":"Root","mountpoint":"/"}]}"#;
    let d = usb_drives(old).unwrap();
    assert_eq!(d.len(), 1);
    assert_eq!((d[0].path.as_str(), d[0].model.as_str(), d[0].size), ("/dev/sdb", "USB drive", 1_006_632_960));
    assert_eq!(plan(&d[0]).layout, "FAT32, no partition table");
    assert!(usb_drives("not json").is_err());
}

#[test]
fn plans_follow_the_bootloader() {
    let base = usb_drives(LSBLK).unwrap().remove(0);
    let with = |pt: &str, parts: &[(&str, &str)]| {
        let mut d = base.clone();
        d.pttype = pt.into();
        d.parts = parts.iter().enumerate().map(|(i, (t, v))| Part { name: format!("sdb{}", i + 1), fstype: (*t).into(), fsver: (*v).into(), ..Default::default() }).collect();
        plan(&d)
    };
    assert_eq!(with("dos", &[("exfat", ""), ("vfat", "FAT16")]).layout, "FAT16 on partition 2");
    assert_eq!(with("dos", &[("vfat", "FAT12")]).action, "format");
    assert_eq!(with("gpt", &[("vfat", "FAT32")]).action, "format");
    assert_eq!(with("", &[]).layout, "no file system, no partition table");
}

#[test]
fn fat_dates_are_utc_calendar_days() {
    let (date, time) = fat_time(1_797_811_200 + 13 * 3600 + 5 * 60 + 9); // 2026-12-21 13:05:09 UTC
    assert_eq!(((date >> 9) + 1980, (date >> 5) & 15, date & 31), (2026, 12, 21));
    assert_eq!((time >> 11, (time >> 5) & 63, (time & 31) * 2), (13, 5, 8));
}

// ---- review-244: only sticks, the same stick, what the loader reads ----

const SWAP: &str = r#"{"blockdevices": [
 {"name":"sdb","path":"/dev/sdb","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":8004304896,"log-sec":512,"vendor":"Generic ","model":"Flash Disk","serial":"AAA111","wwn":null,"hctl":"6:0:0:0","label":null,"uuid":null,"ptuuid":"1234abcd","fstype":null,"fsver":null,"pttype":"dos","fsused":null,"mountpoints":[null],
  "children":[{"name":"sdb1","path":"/dev/sdb1","type":"part","size":8003256320,"fstype":"exfat","fsver":"1.0","label":"PHOTOS","uuid":"1A2B-3C4D","fsused":2147483648,"mountpoints":["/run/media/user/PHOTOS"]}]},
 {"name":"sdc","path":"/dev/sdc","type":"disk","tran":"usb","rm":false,"hotplug":true,"ro":false,"size":2000398934016,"log-sec":512,"vendor":"WD      ","model":"Backup","serial":"WD1","hctl":"7:0:0:0","fstype":"ntfs","label":"Backup","pttype":null,"fsused":900000000000,"mountpoints":["/run/media/user/Backup"]},
 {"name":"sdd","path":"/dev/sdd","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":128035676160,"log-sec":512,"vendor":"","model":"Big Stick","serial":"B1","hctl":"8:0:0:0","fstype":"exfat","pttype":null,"mountpoints":[null]},
 {"name":"sde","path":"/dev/sde","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":31914983424,"log-sec":512,"vendor":"","model":"Reader slot 2","serial":"R1","hctl":"9:0:0:1","fstype":"vfat","fsver":"FAT32","pttype":null,"mountpoints":[null]},
 {"name":"sdf","path":"/dev/sdf","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":15931539456,"log-sec":512,"vendor":"","model":"4-slot reader","serial":"R4","hctl":"10:0:0:0","fstype":"vfat","fsver":"FAT32","pttype":null,"mountpoints":[null]},
 {"name":"sdg","path":"/dev/sdg","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":0,"log-sec":512,"model":"4-slot reader","hctl":"10:0:0:1","mountpoints":[null]},
 {"name":"sdh","path":"/dev/sdh","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":0,"log-sec":512,"model":"4-slot reader","hctl":"10:0:0:2","mountpoints":[null]},
 {"name":"sdi","path":"/dev/sdi","type":"disk","tran":"usb","rm":true,"hotplug":true,"ro":false,"size":4004304896,"log-sec":512,"model":"No address","fstype":"vfat","fsver":"FAT32","pttype":null,"mountpoints":[null]}
]}"#;

#[test]
fn only_sticks_the_radio_reads_get_a_plan() {
    let d = usb_drives(SWAP).unwrap();
    let names: Vec<&str> = d.iter().map(|x| x.name.as_str()).collect();
    assert_eq!(names, ["sdb", "sdd", "sde", "sdf", "sdi"]); // never sdc: a backup drive is hot-plugged, not removable
    let acts: Vec<String> = d.iter().map(|x| plan(x).action).collect();
    assert_eq!(acts, ["format", "never", "never", "never", "never"]); // over 64 GB, LUN 1, 3 LUNs on one device, no HCTL
    assert_eq!(d[3].luns, 3);
    // what the format confirmation names
    assert_eq!((d[0].parts[0].label.as_str(), d[0].parts[0].used), ("PHOTOS", Some(2_147_483_648)));
    assert_eq!(d[0].serial, "AAA111");
}

#[test]
fn a_swapped_or_changed_stick_is_refused() {
    let a = usb_drives(SWAP).unwrap().remove(0);
    let key = a.key.clone();
    assert_eq!(choose(usb_drives(SWAP).unwrap(), |x| x.key == key, "format").unwrap().name, "sdb");
    assert!(choose(usb_drives(SWAP).unwrap(), |x| x.key == key, "write").is_err()); // a format plan is never written as is
    // stick B: same model, size and path, another serial, FAT32: never formatted under A's confirmation
    let b = SWAP.replace("AAA111", "BBB222").replace(
        r#""fstype":"exfat","fsver":"1.0","label":"PHOTOS","uuid":"1A2B-3C4D""#,
        r#""fstype":"vfat","fsver":"FAT32","label":"STICK","uuid":"5E6F-7A8B""#,
    );
    let bd = usb_drives(&b).unwrap();
    assert_eq!((bd[0].path.as_str(), bd[0].model.as_str(), bd[0].size), (a.path.as_str(), a.model.as_str(), a.size));
    assert!(choose(bd.clone(), |x| x.key == key, "format").is_err());
    assert!(choose(bd, |x| x.ident == a.ident, "write").is_err());
    // the same stick, formatted elsewhere in between: same serial, new layout
    assert!(choose(usb_drives(&SWAP.replace("exfat", "ntfs")).unwrap(), |x| x.key == key, "format").is_err());
}

#[test]
fn every_mount_counts_even_where_lsblk_shows_one() {
    let old = r#"{"blockdevices":[
      {"name":"sdb","type":"disk","tran":"usb","rm":"1","hotplug":"1","ro":"0","size":"1006632960","log-sec":"512","hctl":"6:0:0:0","model":"Two mounts","pttype":"dos","mountpoint":null,
       "children":[{"name":"sdb1","type":"part","fstype":"vfat","fsver":"FAT32","mountpoint":"/mnt/stick"}]}]}"#;
    assert_eq!(usb_drives(old).unwrap().len(), 1); // lsblk before 2.37 shows one of the two mounts
    let m = proc_mounts("proc /proc proc rw 0 0\n/dev/sdb1 /mnt/stick vfat rw 0 0\n/dev/sdb1 /home/user/My\\040files vfat rw 0 0\n");
    assert_eq!(m[1], ("sdb1".to_string(), "/home/user/My files".to_string()));
    assert!(usb_drives_with(old, &m).unwrap().is_empty());
}

#[test]
fn logical_partitions_are_not_planned_as_the_loader_skips_them() {
    let mut d = usb_drives(LSBLK).unwrap().remove(0);
    d.parts = vec![
        Part { name: "sdb1".into(), ..Default::default() },
        Part { name: "sdb5".into(), fstype: "vfat".into(), fsver: "FAT32".into(), ..Default::default() },
    ];
    let p = plan(&d);
    assert_eq!((p.action.as_str(), p.layout.as_str()), ("format", "no file system on partition 1"));
}

#[test]
fn the_file_system_must_fit_its_partition_and_the_drive() {
    let i = img("extent", 16);
    mkfs(&i.0, &["-F", "16", "-I"]);
    assert!(find_volume(&mut open(&i.0)).is_ok());
    let part = fs::read(&i.0).unwrap();
    open(&i.0).set_len(12 << 20).unwrap(); // the boot sector still claims 16 MiB
    assert!(matches!(find_volume(&mut open(&i.0)), Err(Problem::Damaged(_))));
    // as partition 1, with an MBR entry 1 MiB shorter than the volume
    let whole = img("extent-mbr", 18);
    let mut w = open(&whole.0);
    let mut mbr = [0u8; 512];
    mbr[0x1BE + 4] = 0x0E;
    mbr[0x1BE + 8..0x1BE + 12].copy_from_slice(&2048u32.to_le_bytes());
    mbr[0x1BE + 12..0x1BE + 16].copy_from_slice(&((part.len() / 512 - 2048) as u32).to_le_bytes());
    mbr[510] = 0x55;
    mbr[511] = 0xAA;
    write_at(&mut w, 0, &mbr).unwrap();
    write_at(&mut w, 2048 * 512, &part).unwrap();
    assert!(matches!(find_volume(&mut w), Err(Problem::Damaged(_))));
}

#[test]
fn the_read_back_goes_through_aligned_reads() {
    let i = img("aligned", 16);
    mkfs(&i.0, &["-F", "16", "-I"]);
    let file = update_file(&firmware(150_000, 7)).unwrap();
    let v = write_and_verify(&mut open(&i.0), &file, 0, |f: &mut File| Ok(Aligned::new(f.try_clone()?)?)).unwrap();
    let mut a = Aligned::new(open(&i.0)).unwrap();
    assert_eq!(read_file(&mut a, &v).unwrap(), file);
    let raw = fs::read(&i.0).unwrap();
    for (off, len) in [(0u64, 512usize), (37, 5000), (4095, 2), ((16 << 20) - 3, 3)] {
        assert_eq!(read_at(&mut a, off, len).unwrap(), raw[off as usize..off as usize + len].to_vec(), "at {off}");
    }
    assert!(read_at(&mut a, (16 << 20) - 1, 2).is_err()); // past the end
}

#[test]
fn device_numbers_read_as_lsblk_shows_them() {
    assert_eq!(dev_majmin(0x810), "8:16");
    assert_eq!(dev_majmin(0x11032c), "259:300");
}

#[test]
fn a_stick_swapped_between_the_check_and_the_open_is_refused() {
    let with = |j: &str| j.replace(r#""name":"sdb","path""#, r#""name":"sdb","maj:min":"8:16","path""#);
    let unmounted = |j: &str| with(j).replace(r#""mountpoints":["/run/media/user/PHOTOS"]"#, r#""mountpoints":[null]"#);
    let a = usb_drives(&with(SWAP)).unwrap().remove(0);
    assert_eq!(a.majmin, "8:16");
    let here = Opened { majmin: "8:16".into(), size: a.size };
    assert!(same_device(&a, &here, &usb_drives(&unmounted(SWAP)).unwrap()).is_ok());
    // stick B plugged in A's place while the password window was up: sdb and 8:16 again, same model and size
    let b = usb_drives(&unmounted(&SWAP.replace("AAA111", "BBB222"))).unwrap();
    assert_eq!((b[0].majmin.as_str(), b[0].path.as_str(), b[0].size), ("8:16", "/dev/sdb", a.size));
    assert!(same_device(&a, &here, &b).is_err());
    // the descriptor on another number or size, the drive mounted again, or no number in the listing
    let fresh = usb_drives(&unmounted(SWAP)).unwrap();
    assert!(same_device(&a, &Opened { majmin: "8:32".into(), size: a.size }, &fresh).is_err());
    assert!(same_device(&a, &Opened { majmin: "8:16".into(), size: a.size - 512 }, &fresh).is_err());
    assert!(same_device(&a, &here, &usb_drives(&with(SWAP)).unwrap()).is_err());
    let old = usb_drives(SWAP).unwrap().remove(0);
    assert!(same_device(&old, &Opened { majmin: String::new(), size: a.size }, &usb_drives(SWAP).unwrap()).is_err());
}

#[test]
fn a_format_needs_this_drives_fresh_confirmation_once() {
    let c = Confirm::default();
    // no confirmation: a write goes on, a format doesn't
    assert!(allow_format(&c, false, None, "A", 100).is_ok());
    assert!(allow_format(&c, true, None, "A", 100).is_err());
    assert!(allow_format(&c, true, Some(""), "A", 100).is_err());
    // this drive's token, once
    let t = c.issue("A", "t1".into(), 100);
    assert!(allow_format(&c, true, Some(&t), "A", 100 + CONFIRM_SECS).is_ok());
    assert!(allow_format(&c, true, Some(&t), "A", 101).is_err());
    // another drive's token; a wrong token, which uses up the right one; an old one; one a newer confirmation replaced
    c.issue("B", "t2".into(), 100);
    assert!(allow_format(&c, true, Some("t2"), "A", 100).is_err());
    c.issue("A", "t3".into(), 100);
    assert!(allow_format(&c, true, Some("t4"), "A", 100).is_err());
    assert!(allow_format(&c, true, Some("t3"), "A", 100).is_err());
    c.issue("A", "t5".into(), 100);
    assert!(allow_format(&c, true, Some("t5"), "A", 101 + CONFIRM_SECS).is_err());
    c.issue("A", "t6".into(), 100);
    c.issue("A", "t7".into(), 100);
    assert!(allow_format(&c, true, Some("t6"), "A", 100).is_err());
    // a write leaves the confirmation for the format
    c.issue("A", "t8".into(), 100);
    assert!(allow_format(&c, false, None, "A", 100).is_ok());
    assert!(allow_format(&c, true, Some("t8"), "A", 100).is_ok());
}

#[test]
fn a_failure_after_the_format_says_the_stick_was_formatted() {
    let gone = choose(vec![], |_| true, "write").unwrap_err();
    assert!(gone.contains("Nothing was changed"));
    let s = formatted_but(&gone);
    assert!(s.contains("was formatted") && s.contains("That drive is gone") && !s.contains("Nothing was"), "{s}");
}

/// The app's format dialog, answered by the test; it keeps what it was asked.
struct Says(Answer, std::cell::RefCell<Vec<String>>);
impl Ask for Says {
    fn ask(&self, title: &str, text: &str) -> Answer {
        self.1.borrow_mut().push(format!("{title}\n{text}"));
        self.0
    }
}
fn says(a: Answer) -> Says {
    Says(a, Default::default())
}
fn swap_list() -> Result<Vec<Drive>, String> {
    usb_drives(SWAP)
}

#[test]
fn only_the_erase_click_in_the_apps_dialog_gives_a_format_token() {
    let d = usb_drives(SWAP).unwrap().remove(0);
    let key = d.key.clone();
    // Leave, closed, timed out: no token, and an older one is gone too
    for no in [Answer::Leave, Answer::Closed, Answer::TimedOut] {
        let c = Confirm::default();
        c.issue(&key, "old".into(), 100);
        let a = says(no);
        assert!(confirm_format(&c, swap_list, &key, &a, || Ok("t".into()), || 100).is_err(), "{no:?}");
        assert_eq!(a.1.borrow().len(), 1, "{no:?}");
        assert!(allow_format(&c, true, Some("old"), &key, 100).is_err(), "{no:?}");
        assert!(allow_format(&c, true, Some("t"), &key, 100).is_err(), "{no:?}");
    }
    // Erase: the token, once; the dialog named the drive and said it will be erased
    let c = Confirm::default();
    let a = says(Answer::Erase);
    let t = confirm_format(&c, swap_list, &key, &a, || Ok("t".into()), || 100).unwrap();
    let said = a.1.borrow()[0].clone();
    for part in [ASK_TITLE, "will be erased", "can't be undone", "serial AAA111", d.model.as_str(), d.path.as_str(), size_text(d.size).as_str()] {
        assert!(said.contains(part), "{part:?} not in {said:?}");
    }
    assert!(allow_format(&c, true, Some(&t), &key, 100).is_ok());
    assert!(allow_format(&c, true, Some(&t), &key, 100).is_err());
    // a drive that's gone, or not one to format: no dialog, no token
    let a = says(Answer::Erase);
    assert!(confirm_format(&c, swap_list, "no such key", &a, || Ok("t".into()), || 100).is_err());
    assert!(a.1.borrow().is_empty());
    // another stick at the same path while the dialog was open: Erase, but no token
    let n = std::cell::Cell::new(0);
    let swapped = || {
        n.set(n.get() + 1);
        usb_drives(&if n.get() == 1 { SWAP.to_string() } else { SWAP.replace("AAA111", "BBB222") })
    };
    assert!(confirm_format(&c, swapped, &key, &says(Answer::Erase), || Ok("t".into()), || 100).is_err());
    assert!(allow_format(&c, true, Some("t"), &key, 100).is_err());
}

/// Asks again from inside the dialog, as a second call from the page while the first dialog is open.
struct Again<'a>(&'a Confirm, String, std::cell::RefCell<Option<(Result<String, String>, usize)>>);
impl Ask for Again<'_> {
    fn ask(&self, _: &str, _: &str) -> Answer {
        let inner = says(Answer::Erase);
        let r = confirm_format(self.0, swap_list, &self.1, &inner, || Ok("t2".into()), || 100);
        let asked = inner.1.borrow().len();
        *self.2.borrow_mut() = Some((r, asked));
        Answer::Leave
    }
}

#[test]
fn one_format_dialog_at_a_time() {
    let key = usb_drives(SWAP).unwrap().remove(0).key;
    let c = Confirm::default();
    let again = Again(&c, key.clone(), Default::default());
    assert!(confirm_format(&c, swap_list, &key, &again, || Ok("t1".into()), || 100).is_err());
    let (second, asked) = again.2.borrow_mut().take().unwrap();
    assert!(second.unwrap_err().contains("already asking"));
    assert_eq!(asked, 0);
    assert!(allow_format(&c, true, Some("t2"), &key, 100).is_err());
    // the first dialog's end lets the next one ask
    assert_eq!(confirm_format(&c, swap_list, &key, &says(Answer::Erase), || Ok("t3".into()), || 100).unwrap(), "t3");
}
