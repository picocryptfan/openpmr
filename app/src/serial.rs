//! The radio's serial port: found by its USB ids, and read by `pump` until it goes (unplugged, radio off). The hub
//! (hub.rs) opens it with DTR on and RTS off before any byte goes out (the RTS rule, docs/protocol.md §6.5).

use serde::Serialize;
use serialport::{SerialPortInfo, SerialPortType};
use std::io::{ErrorKind, Read};
use std::sync::atomic::{AtomicBool, Ordering};
#[cfg(test)]
use {serialport::SerialPort, std::io::Write, std::sync::Arc, std::time::Duration};

/// The radios' serial ports by model and USB ids (firmware/usbid/usb_ident.c). The stock firmware and ours use the
/// same ids. The TBR-119 and Q900 get their rows once their ids are read from a unit.
pub const RADIO_IDS: &[(&str, u16, u16)] = &[("PMR-171", 0x5680, 0x5740)];

/// A radio's serial port as the page sees it.
#[derive(Serialize, Clone, Debug, PartialEq)]
pub struct Found {
    pub path: String,
    pub model: String,
    pub vid: u16,
    pub pid: u16,
    pub serial: Option<String>,
    pub product: Option<String>,
}

/// The radios among `ports`, in path order, each once.
pub fn find_radios(ports: &[SerialPortInfo]) -> Vec<Found> {
    let mut out: Vec<Found> = ports
        .iter()
        .filter_map(|p| match &p.port_type {
            SerialPortType::UsbPort(u) => RADIO_IDS
                .iter()
                .find(|(_, vid, pid)| *vid == u.vid && *pid == u.pid)
                .map(|(model, _, _)| Found {
                    path: p.port_name.clone(),
                    model: model.to_string(),
                    vid: u.vid,
                    pid: u.pid,
                    serial: u.serial_number.clone(),
                    product: u.product.clone(),
                }),
            _ => None,
        })
        .collect();
    out.sort_by(|a, b| a.path.cmp(&b.path));
    out.dedup_by(|a, b| a.path == b.path);
    out
}

pub fn list_radios() -> Result<Vec<Found>, String> {
    serialport::available_ports()
        .map(|p| find_radios(&p))
        .map_err(|e| e.to_string())
}

/// How a read loop ended: asked to stop, or the port went.
#[derive(Debug, PartialEq)]
pub enum Ending {
    Stopped,
    Lost(String),
}

/// Reads `r` until `stop` is set or the port goes, handing each chunk to `sink` (false from `sink`: the page is gone).
/// A read timeout only checks `stop` again; end of stream or any other error is the port going.
pub fn pump<R: Read>(mut r: R, stop: &AtomicBool, mut sink: impl FnMut(Vec<u8>) -> bool) -> Ending {
    let mut buf = vec![0u8; 4096];
    while !stop.load(Ordering::Relaxed) {
        match r.read(&mut buf) {
            Ok(0) => return Ending::Lost("end of stream".into()),
            Ok(n) => {
                if !sink(buf[..n].to_vec()) {
                    return Ending::Lost("page gone".into());
                }
            }
            Err(e)
                if matches!(
                    e.kind(),
                    ErrorKind::TimedOut | ErrorKind::Interrupted | ErrorKind::WouldBlock
                ) => {}
            Err(e) => return Ending::Lost(e.to_string()),
        }
    }
    Ending::Stopped
}

/// What the event channel tells the page besides data.
#[derive(Serialize, Clone)]
#[serde(tag = "kind", rename_all = "lowercase")]
pub enum Event {
    Lost { why: String },
}

#[tauri::command]
pub async fn serial_find() -> Result<Vec<Found>, String> {
    list_radios()
}

#[cfg(test)]
mod tests {
    use super::*;
    use serialport::UsbPortInfo;

    fn usb(path: &str, vid: u16, pid: u16, serial: &str) -> SerialPortInfo {
        SerialPortInfo {
            port_name: path.into(),
            port_type: SerialPortType::UsbPort(UsbPortInfo {
                vid,
                pid,
                serial_number: Some(serial.into()),
                manufacturer: Some("Made Up".into()),
                product: Some("Made-up port".into()),
            }),
        }
    }

    #[test]
    fn finds_the_radio_among_other_ports() {
        let ports = vec![
            usb("/dev/ttyUSB0", 0x1a86, 0x7523, "A1"),
            SerialPortInfo {
                port_name: "/dev/ttyS0".into(),
                port_type: SerialPortType::PciPort,
            },
            usb("/dev/ttyACM1", 0x5680, 0x5740, "R1"),
            SerialPortInfo {
                port_name: "/dev/rfcomm0".into(),
                port_type: SerialPortType::BluetoothPort,
            },
            usb("/dev/ttyACM0", 0x0483, 0x5740, "ST"),
        ];
        let found = find_radios(&ports);
        assert_eq!(found.len(), 1);
        assert_eq!(found[0].path, "/dev/ttyACM1");
        assert_eq!(found[0].model, "PMR-171");
        assert_eq!(found[0].serial.as_deref(), Some("R1"));
    }

    #[test]
    fn two_radios_in_path_order_each_once() {
        let ports = vec![
            usb("/dev/ttyACM3", 0x5680, 0x5740, "R2"),
            usb("/dev/ttyACM2", 0x5680, 0x5740, "R1"),
            usb("/dev/ttyACM2", 0x5680, 0x5740, "R1"),
        ];
        let paths: Vec<String> = find_radios(&ports).into_iter().map(|f| f.path).collect();
        assert_eq!(paths, vec!["/dev/ttyACM2", "/dev/ttyACM3"]);
    }

    #[test]
    fn none_when_no_radio() {
        assert!(find_radios(&[]).is_empty());
        assert!(find_radios(&[usb("/dev/ttyACM0", 0x5680, 0x5741, "X")]).is_empty());
    }

    struct Script(Vec<std::io::Result<Vec<u8>>>);
    impl Read for Script {
        fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
            match self.0.remove(0) {
                Ok(b) => {
                    buf[..b.len()].copy_from_slice(&b);
                    Ok(b.len())
                }
                Err(e) => Err(e),
            }
        }
    }

    #[test]
    fn pump_passes_data_and_rides_out_timeouts_until_the_port_goes() {
        let stop = AtomicBool::new(false);
        let mut got = Vec::new();
        let r = Script(vec![
            Ok(vec![1, 2]),
            Err(ErrorKind::TimedOut.into()),
            Ok(vec![3]),
            Err(std::io::Error::new(ErrorKind::BrokenPipe, "unplugged")),
        ]);
        let end = pump(r, &stop, |b| {
            got.extend(b);
            true
        });
        assert_eq!(got, vec![1, 2, 3]);
        assert_eq!(end, Ending::Lost("unplugged".into()));
    }

    #[test]
    fn pump_stops_when_asked() {
        let stop = AtomicBool::new(true);
        assert_eq!(pump(Script(vec![]), &stop, |_| true), Ending::Stopped);
    }

    /// A pty pair: 256 KB through the read loop, timed, then the far end closes and the loop reports `lost`.
    #[cfg(unix)]
    #[test]
    fn pump_on_a_pty_pair_streams_then_reports_lost() {
        let (mut far, mut near) = serialport::TTYPort::pair().expect("pty pair");
        near.set_timeout(Duration::from_millis(100)).unwrap();
        let stop = Arc::new(AtomicBool::new(false));
        let s2 = stop.clone();
        let reader = std::thread::spawn(move || {
            let mut n = 0usize;
            let end = pump(near, &s2, |b| {
                n += b.len();
                true
            });
            (n, end)
        });
        let total = 256 * 1024;
        let t0 = std::time::Instant::now();
        let chunk: Vec<u8> = (0..1024).map(|i| b'a' + (i % 26) as u8).collect();
        for _ in 0..total / 1024 {
            far.write_all(&chunk).unwrap();
        }
        far.flush().unwrap();
        std::thread::sleep(Duration::from_millis(300));
        let secs = t0.elapsed().as_secs_f64();
        drop(far);
        let (n, end) = reader.join().unwrap();
        eprintln!(
            "pty: {n} bytes in {secs:.3} s with a 300 ms settle, {:.0} KB/s or better",
            n as f64 / 1024.0 / secs
        );
        assert_eq!(n, total);
        assert!(matches!(end, Ending::Lost(_)), "{end:?}");
        stop.store(true, Ordering::Relaxed);
    }
}
