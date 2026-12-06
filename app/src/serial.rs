//! The serial bridge behind link.js's NativeTransport. It finds the radio by its USB ids, opens the port with DTR on
//! and RTS off before any byte goes out (the RTS rule, docs/protocol.md §6.5), streams what it reads to the page on a
//! channel, and reports `lost` when the port goes (unplugged, radio off).

use serde::Serialize;
use serialport::{SerialPort, SerialPortInfo, SerialPortType};
use std::collections::HashMap;
use std::io::{ErrorKind, Read, Write};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tauri::ipc::{Channel, InvokeBody, InvokeResponseBody, Request};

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
            SerialPortType::UsbPort(u) => RADIO_IDS.iter().find(|(_, vid, pid)| *vid == u.vid && *pid == u.pid).map(
                |(model, _, _)| Found {
                    path: p.port_name.clone(),
                    model: model.to_string(),
                    vid: u.vid,
                    pid: u.pid,
                    serial: u.serial_number.clone(),
                    product: u.product.clone(),
                },
            ),
            _ => None,
        })
        .collect();
    out.sort_by(|a, b| a.path.cmp(&b.path));
    out.dedup_by(|a, b| a.path == b.path);
    out
}

pub fn list_radios() -> Result<Vec<Found>, String> {
    serialport::available_ports().map(|p| find_radios(&p)).map_err(|e| e.to_string())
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
            Err(e) if matches!(e.kind(), ErrorKind::TimedOut | ErrorKind::Interrupted | ErrorKind::WouldBlock) => {}
            Err(e) => return Ending::Lost(e.to_string()),
        }
    }
    Ending::Stopped
}

struct Open {
    port: Mutex<Box<dyn SerialPort>>,
    stop: Arc<AtomicBool>,
}

/// The ports the page has open, by the id `serial_open` gave it.
#[derive(Default)]
pub struct Ports {
    next: AtomicU32,
    open: Mutex<HashMap<u32, Arc<Open>>>,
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

/// Opens `path`, sets RTS then DTR as asked before returning (so before the page's first write), and starts the read
/// loop. Bytes go out raw on `data`; `lost` goes on `events` once.
#[tauri::command]
pub async fn serial_open(
    state: tauri::State<'_, Ports>,
    path: String,
    baud: u32,
    dtr: bool,
    rts: bool,
    data: Channel<InvokeResponseBody>,
    events: Channel<Event>,
) -> Result<u32, String> {
    let mut port = serialport::new(&path, baud)
        .timeout(Duration::from_millis(100))
        .open()
        .map_err(|e| format!("{path}: {e}"))?;
    // Opening raises DTR and RTS; RTS goes low at once and stays low: frames key the radio, RTS never does.
    port.write_request_to_send(rts).map_err(|e| format!("{path}: RTS: {e}"))?;
    port.write_data_terminal_ready(dtr).map_err(|e| format!("{path}: DTR: {e}"))?;
    let reader = port.try_clone().map_err(|e| format!("{path}: {e}"))?;
    let id = state.next.fetch_add(1, Ordering::Relaxed) + 1;
    let stop = Arc::new(AtomicBool::new(false));
    state.open.lock().unwrap().insert(id, Arc::new(Open { port: Mutex::new(port), stop: stop.clone() }));
    std::thread::Builder::new()
        .name(format!("serial-{id}"))
        .spawn(move || {
            if let Ending::Lost(why) = pump(reader, &stop, |b| data.send(InvokeResponseBody::Raw(b)).is_ok()) {
                let _ = events.send(Event::Lost { why });
            }
        })
        .map_err(|e| e.to_string())?;
    Ok(id)
}

/// Writes the request's raw body to the port named by its `port` header.
#[tauri::command]
pub async fn serial_write(state: tauri::State<'_, Ports>, request: Request<'_>) -> Result<(), String> {
    let id: u32 = request
        .headers()
        .get("port")
        .and_then(|v| v.to_str().ok())
        .and_then(|s| s.parse().ok())
        .ok_or("no port id")?;
    let InvokeBody::Raw(bytes) = request.body() else { return Err("expected raw bytes".into()) };
    let open = state.open.lock().unwrap().get(&id).cloned().ok_or("port closed")?;
    let mut p = open.port.lock().unwrap();
    p.write_all(bytes).and_then(|_| p.flush()).map_err(|e| e.to_string())
}

/// Stops the read loop, drops DTR and RTS and closes the port. Closing one that is gone is fine.
#[tauri::command]
pub async fn serial_close(state: tauri::State<'_, Ports>, id: u32) -> Result<(), String> {
    let open = state.open.lock().unwrap().remove(&id);
    if let Some(open) = open {
        open.stop.store(true, Ordering::Relaxed);
        if let Ok(mut p) = open.port.lock() {
            let _ = p.write_data_terminal_ready(false);
            let _ = p.write_request_to_send(false);
        }
    }
    Ok(())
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
                #[cfg(feature = "usbportinfo-interface")]
                interface: None,
            }),
        }
    }

    #[test]
    fn finds_the_radio_among_other_ports() {
        let ports = vec![
            usb("/dev/ttyUSB0", 0x1a86, 0x7523, "A1"),
            SerialPortInfo { port_name: "/dev/ttyS0".into(), port_type: SerialPortType::PciPort },
            usb("/dev/ttyACM1", 0x5680, 0x5740, "R1"),
            SerialPortInfo { port_name: "/dev/rfcomm0".into(), port_type: SerialPortType::BluetoothPort },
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
        eprintln!("pty: {n} bytes in {secs:.3} s with a 300 ms settle, {:.0} KB/s or better", n as f64 / 1024.0 / secs);
        assert_eq!(n, total);
        assert!(matches!(end, Ending::Lost(_)), "{end:?}");
        stop.store(true, Ordering::Relaxed);
    }
}
