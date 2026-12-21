// OpenPMR in its own window: the page in web/, built in, and the radio's link in a hub (hub.rs) that link.js's
// NativeTransport and the rigctld server use. One instance only, so two windows never fight over the radio's port.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod hub;
mod remote;
mod rigctld;
mod serial;

use tauri::Manager;

/// A file of the firmware built into the app (`firmware/` beside the page), from the app's embedded files. The page
/// can't fetch() its own files in the Linux webview (6 Dec 2026: the app said no firmware came with it), so it asks here.
#[tauri::command]
fn builtin_firmware(app: tauri::AppHandle, name: String) -> Result<Vec<u8>, String> {
    if name != "manifest.json" && name != "FW-NEW.bin" {
        return Err("not a file of the built-in firmware".into());
    }
    app.asset_resolver()
        .get(format!("firmware/{name}"))
        .map(|a| a.bytes)
        .ok_or_else(|| "none".into())
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    // Answered before any window or display is touched, so they work headless.
    if args.iter().any(|a| a == "--version" || a == "-V") {
        println!("OpenPMR {}", env!("CARGO_PKG_VERSION"));
        return;
    }
    if args.iter().any(|a| a == "--list-radios") {
        match serial::list_radios() {
            Ok(found) if found.is_empty() => println!("No radio found on USB."),
            Ok(found) => found
                .iter()
                .for_each(|f| println!("{} {} {:04x}:{:04x}", f.path, f.model, f.vid, f.pid)),
            Err(e) => println!("Could not list serial ports: {e}"),
        }
        return;
    }
    tauri::Builder::default()
        .plugin(tauri_plugin_single_instance::init(|app, _args, _cwd| {
            // A second start brings the first window forward instead of opening another.
            if let Some(w) = app.get_webview_window("main") {
                let _ = w.unminimize();
                let _ = w.show();
                let _ = w.set_focus();
            }
        }))
        .manage(hub::Hubs::default())
        .manage(remote::Remotes::default())
        .manage(rigctld::Rigctld::default())
        .invoke_handler(tauri::generate_handler![
            serial::serial_find,
            hub::hub_open,
            hub::hub_write,
            hub::hub_close,
            remote::remote_start,
            remote::remote_stop,
            remote::remote_list,
            remote::remote_revoke,
            rigctld::rigctld_start,
            rigctld::rigctld_stop,
            rigctld::rigctld_reply,
            rigctld::rigctld_quiet,
            builtin_firmware
        ])
        .run(tauri::generate_context!())
        .expect("OpenPMR could not open its window");
}
