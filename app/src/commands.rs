//! What the page asks the app for, as Tauri commands: the radio's link, the rigctld server, the devices that share the
//! radio, and a radio at home. Only the app with a window has this file; the connector (connector.rs) shares the rest.
use crate::hub::{Delivery, HubLink, Hubs, Level, Role};
use crate::remote::{Own, Remotes, Status, PORT};
use crate::rigctld::{page_reply, quiet_setting, start_error, Answer, Link, LinkErr, Rigctld, Server};
use crate::reach;
use crate::road::{self, later, never, Fault};
use crate::serial::{list_radios, Event, Found};
use std::net::SocketAddr;
use std::path::PathBuf;
use std::sync::atomic::Ordering;
use std::sync::{Arc, Mutex, MutexGuard};
use tauri::ipc::{Channel, InvokeResponseBody};

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> { m.lock().unwrap_or_else(|e| e.into_inner()) }

#[tauri::command]
pub async fn serial_find() -> Result<Vec<Found>, String> {
    list_radios()
}

/// The page as the hub's client.
fn page_on(r: &road::Road, data: Channel<InvokeResponseBody>, events: Channel<Event>) -> u32 {
    let end = r.end.clone();
    r.hub.attach(
        Role::Local,
        Box::new(move |d| match d {
            Delivery::Bytes(b) => data.send(InvokeResponseBody::Raw(b)).is_ok(),
            Delivery::Lost(why) => {
                let f = lock(&end).clone().unwrap_or_else(|| later(why));
                let _ = events.send(Event::Lost { why: f.why, again: f.again });
                true
            }
        }),
    )
}

/// Opens `path` as `serial_open` did (RTS then DTR set before any byte, the RTS rule, docs/protocol.md §6.5), puts
/// the hub on it (road.rs) and makes the page its first client. Bytes go to the page on `data`; `lost` goes on `events`.
#[tauri::command]
pub async fn hub_open(
    state: tauri::State<'_, Hubs>,
    path: String,
    baud: u32,
    dtr: bool,
    rts: bool,
    data: Channel<InvokeResponseBody>,
    events: Channel<Event>,
) -> Result<u32, String> {
    let loads = state.loads();
    let old = lock(&state.slot).take();
    if let Some(h) = old {
        h.close();
    }
    let road = road::cable(&path, baud, dtr, rts)?;
    let id = page_on(&road, data, events);
    state.keep(road.hub, loads)?;
    Ok(id)
}

/// The page's bytes for the radio. Plain JSON arguments, as `serial_write` had (Linux's postMessage IPC).
#[tauri::command]
pub async fn hub_write(state: tauri::State<'_, Hubs>, port: u32, data: Vec<u8>) -> Result<(), String> {
    let hub = lock(&state.slot).clone().ok_or("port closed")?;
    if hub.from_client(port, &data) {
        Ok(())
    } else {
        Err("port closed".into())
    }
}

/// The page closes the link: the hub sends BYE, tells its other clients and lets the port go. Closing one that is
/// gone is fine.
#[tauri::command]
pub async fn hub_close(state: tauri::State<'_, Hubs>, id: u32) -> Result<(), String> {
    let hub = {
        let mut g = lock(&state.slot);
        match g.as_ref() {
            Some(h) if h.has_client(id) => g.take(),
            _ => None,
        }
    };
    if let Some(h) = hub {
        let _ = tauri::async_runtime::spawn_blocking(move || h.close()).await;
    }
    Ok(())
}

/// Starts the server on 127.0.0.1:`port` (one already running stops first); requests go to the page on `requests`.
#[tauri::command]
pub async fn rigctld_start(
    state: tauri::State<'_, Rigctld>,
    hubs: tauri::State<'_, Hubs>,
    port: u16,
    quiet: Option<u64>,
) -> Result<u16, String> {
    let old = lock(&state.run).take(); // stopped outside the lock: it may unkey through the page
    let _ = tauri::async_runtime::spawn_blocking(move || drop(old)).await; // off the async threads: it joins threads
    // A client of the hub, no longer of the page (docs/reports/app-hub.md); the page's requests channel is ignored.
    let link: Arc<dyn Link> = Arc::new(HubLink::with_slot(hubs.slot.clone()));
    let server = Server::start_limited(port, link.clone(), quiet_setting(quiet)).map_err(|e| start_error(port, &e))?;
    let p = server.port();
    *lock(&state.run) = Some((server, link));
    Ok(p)
}

/// Stops the server; a client's key-up ends.
#[tauri::command]
pub async fn rigctld_stop(state: tauri::State<'_, Rigctld>) -> Result<(), String> {
    let old = lock(&state.run).take();
    let _ = tauri::async_runtime::spawn_blocking(move || drop(old)).await;
    Ok(())
}

/// Sets the running server's quiet time, in seconds (0: Off), from its next key-up; with no server running there is
/// nothing to set: the page passes the setting again at `rigctld_start`.
#[tauri::command]
pub async fn rigctld_quiet(state: tauri::State<'_, Rigctld>, quiet: u64) -> Result<(), String> {
    if let Some((server, _)) = lock(&state.run).as_ref() {
        server.set_quiet(quiet_setting(Some(quiet)));
    }
    Ok(())
}

/// The page's answer to request `id`: `answer`, or `error` saying why not. True asks the page to unkey: a key-up
/// answered after its call gave up, or after its server stopped.
#[tauri::command]
pub async fn rigctld_reply(id: u64, answer: Option<Answer>, error: Option<LinkErr>) -> Result<bool, String> {
    Ok(page_reply(id, match (answer, error) {
        (_, Some(e)) => Err(e),
        (Some(a), None) => Ok(a),
        (None, None) => Err(LinkErr::Page),
    }))
}

fn dir(app: &tauri::AppHandle) -> Result<PathBuf, String> {
    use tauri::Manager;
    app.path().app_config_dir().map_err(|e| e.to_string())
}
fn every_address() -> SocketAddr { SocketAddr::from(([0, 0, 0, 0], PORT)) }

/// The app starts: the server too, if the person at the computer left the switch on.
pub fn at_start(app: &tauri::AppHandle) {
    use tauri::Manager;
    if let Ok(d) = dir(app) {
        app.state::<Remotes>().run(app.state::<Hubs>().slot.clone(), &d, every_address());
    }
}

// The page's commands. Each answers with the state after it.
#[tauri::command(async)]
pub fn remote_status(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>) -> Result<Status, String> { remotes.status(&dir(&app)?) }
#[tauri::command(async)]
pub fn remote_switch(app: tauri::AppHandle, hubs: tauri::State<'_, Hubs>, remotes: tauri::State<'_, Remotes>, on: bool) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.switch(hubs.slot.clone(), &d, every_address(), on)?;
    remotes.status(&d)
}
#[tauri::command(async)]
pub fn remote_code(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>, on: bool) -> Result<Status, String> {
    remotes.code(on)?;
    remotes.status(&dir(&app)?)
}
#[tauri::command(async)]
pub fn remote_level(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>, who: String, tune: bool) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.level(&d, &who, if tune { Level::Tune } else { Level::Listen })?;
    remotes.status(&d)
}
#[tauri::command(async)]
pub fn remote_let(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>, who: String) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.let_in(&d, &who)?;
    remotes.status(&d)
}
/// The person has read who stopped a sending: the line goes.
#[tauri::command(async)]
pub fn remote_stop_seen(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>) -> Result<Status, String> {
    remotes.stop_seen();
    remotes.status(&dir(&app)?)
}
#[tauri::command(async)]
pub fn remote_remove(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>, who: String) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.remove(&d, &who)?;
    remotes.status(&d)
}
/// The tick "May connect from away", for one device, and the one that goes round a VPN on this computer.
#[tauri::command(async)]
pub fn remote_away(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>, who: String, on: bool) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.away(&d, &who, on)?;
    remotes.status(&d)
}
#[tauri::command(async)]
pub fn remote_round(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>, on: bool) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.go_round(&d, on)?;
    remotes.status(&d)
}
/// "Stay reachable from away": hours, 0 for always.
#[tauri::command(async)]
pub fn remote_stay(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>, hours: u32) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.stay(&d, hours)?;
    remotes.status(&d)
}
#[tauri::command(async)]
pub fn remote_cut(app: tauri::AppHandle, remotes: tauri::State<'_, Remotes>) -> Result<Status, String> {
    let d = dir(&app)?;
    remotes.cut(&d)?;
    remotes.status(&d)
}

// My radio at home (road.rs): the homes this device is paired with, by name.
#[tauri::command(async)]
pub fn home_list(app: tauri::AppHandle) -> Result<Vec<String>, String> { Ok(road::homes(&dir(&app)?)?.into_iter().map(|h| h.name).collect()) }

/// The homes after a pairing, and what of it could not be kept, in words.
#[derive(serde::Serialize)]
pub struct Homes {
    homes: Vec<String>,
    note: String,
}

/// Pairs with the home computer at `address` by the code it shows, and keeps it as `name`. Without a code: the home of that
/// name, paired already, is at `address` from now on.
#[tauri::command(async)]
pub fn home_pair(app: tauri::AppHandle, name: String, address: String, code: String) -> Result<Homes, String> {
    let d = dir(&app)?;
    let name = crate::remote::clean_name(&name);
    if code.is_empty() {
        road::move_home(&d, &name, &address)?;
        return Ok(Homes { homes: home_list(app)?, note: String::new() });
    }
    let own = Own::load(Some(&d)).map_err(|e| e.to_string())?;
    let (pin, _, note) = road::pair(&address, &code, &road::my_name(), &own, &d).map_err(|f| f.why)?;
    road::keep_home(&d, road::Home { name, address: address.trim().into(), pin, code: String::new() })?;
    Ok(Homes { homes: home_list(app)?, note: note.unwrap_or_default().into() })
}
#[tauri::command(async)]
pub fn home_forget(app: tauri::AppHandle, name: String) -> Result<Vec<String>, String> {
    road::forget_home(&dir(&app)?, &name)?;
    home_list(app)
}

/// The attempt to reach a radio at home that runs now, and the pace of those that follow each other by themselves.
#[derive(Default)]
pub struct Reach {
    stop: Mutex<reach::Stop>,
    pace: Arc<reach::Pace>,
}
impl Reach {
    /// Ends it, and everything of it.
    pub fn end(&self) { lock(&self.stop).store(true, Ordering::SeqCst); }
    fn begin(&self) -> reach::Stop {
        let mut g = lock(&self.stop);
        g.store(true, Ordering::SeqCst);
        *g = reach::Stop::default();
        g.clone()
    }
}
/// The person doesn't want to wait any longer.
#[tauri::command]
pub async fn home_stop(now: tauri::State<'_, Reach>) -> Result<(), String> {
    now.end();
    Ok(())
}

/// `by_hand`: a person pressed Connect. Opens the line to the home `name`, with a hub at this end and the page as its client, as `hub_open` does on a cable.
/// An error says whether trying again by itself makes sense.
#[tauri::command]
pub async fn home_open(
    app: tauri::AppHandle,
    state: tauri::State<'_, Hubs>,
    now: tauri::State<'_, Reach>,
    name: String,
    by_hand: bool,
    data: Channel<InvokeResponseBody>,
    events: Channel<Event>,
) -> Result<u32, Fault> {
    let loads = state.loads();
    let old = lock(&state.slot).take();
    if let Some(h) = old {
        h.close();
    }
    let d = dir(&app).map_err(never)?;
    let (stop, pace, tells) = (now.begin(), now.pace.clone(), events.clone());
    let road = tauri::async_runtime::spawn_blocking(move || {
        let home = road::homes(&d).map_err(never)?.into_iter().find(|h| h.name == name).ok_or_else(|| never("This device isn't paired with that computer."))?;
        let own = Own::load(Some(&d)).map_err(|e| never(e.to_string()))?;
        if by_hand {
            pace.anew();
        }
        pace.reach(&home, &own, &d, &stop, &|s| {
            if let reach::Step::Away(_) = s {
                let _ = tells.send(Event::Looks { why: reach::LOOKING.into() });
            }
        })
    })
    .await
    .map_err(|e| later(e.to_string()))??;
    let id = page_on(&road, data, events);
    state.keep(road.hub, loads).map_err(later)?;
    Ok(id)
}

#[cfg(test)]
mod tests {
    /// A command that is neither `async` nor marked so runs on the window's own thread. These ask the system about the
    /// cards, or wait for a lock: should one of them hang there, "Cut them off" would hang with it.
    #[test]
    fn no_command_here_runs_on_the_windows_own_thread() {
        let l: Vec<&str> = include_str!("commands.rs").lines().collect();
        let of = |mark: &str| l.windows(2).filter(|w| w[0] == mark).map(|w| w[1]).collect::<Vec<_>>();
        assert!(of("#[tauri::command(async)]").iter().any(|f| f.contains("fn remote_stop_seen(")));
        let held: Vec<_> = of("#[tauri::command]").into_iter().filter(|f| !f.starts_with("pub async fn ")).collect();
        assert!(held.is_empty(), "{held:?}");
    }
}
