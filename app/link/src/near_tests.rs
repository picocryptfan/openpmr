// near.rs: the rule on made-up networks, one thing wrong in each; what Linux says of a card; and that nothing turns it off.
// `pretended` is the only way in for a test: it is compiled into test programs alone, and gives an address inside this
// computer the place of a device on one of these networks.
use super::*;

const HOME: u32 = 2;
const VPN: u32 = 5;
fn ip(s: &str) -> Ipv4Addr { s.parse().unwrap() }
fn card(no: u32, real: bool, at: &str, bits: u8) -> Card { Card { no, real, nets: vec![(ip(at), bits)] } }

/// A home at 192.168.1.10 with its router at .1, a VPN's card beside it, and `peer`, whose connection came in on `card`.
fn sight(card_no: u32, peer: &str) -> Sight {
    let cards = vec![card(1, false, "127.0.0.1", 8), card(HOME, true, "192.168.1.10", 24), card(VPN, false, "10.8.0.1", 24)];
    Sight { cards, gateways: vec![ip("192.168.1.1")], card: card_no, peer: peer.parse().unwrap(), beside: true }
}
fn on(real_card: Card, gateway: &str, peer: &str) -> Sight { Sight { card: real_card.no, cards: vec![real_card], gateways: vec![ip(gateway)], peer: peer.parse().unwrap(), beside: true } }

#[test]
fn the_way_past_a_vpn_is_the_real_card_with_a_gateway() {
    let l = |cards: Vec<Card>, g: &str| leads_out(&cards, &[ip("10.8.0.2"), ip(g)]);
    let (vpn, home) = (|| card(VPN, false, "10.8.0.1", 24), || card(HOME, true, "192.168.1.10", 24));
    assert_eq!(l(vec![vpn(), home()], "192.168.1.1"), Some(HOME));
    assert_eq!(l(vec![vpn()], "192.168.1.1"), None, "a VPN alone");
    assert_eq!(l(vec![vpn(), home()], "192.168.9.1"), None, "a card that leads nowhere");
}

#[test]
fn a_vpn_that_carries_the_way_out_is_noticed() {
    let s = sight(HOME, "192.168.1.20");
    let vpn = |me: &str| by_vpn(&s.cards, &s.gateways, me.parse().unwrap());
    assert!(vpn("10.8.0.1"), "sent from the VPN's card");
    assert!(!vpn("192.168.1.10"), "the VPN is there, and carries only its own");
    assert!(!vpn("10.99.0.1"), "no card of this computer's");
    assert!(!by_vpn(&s.cards, &[], "10.8.0.1".parse().unwrap()), "no way out beside it");
}

/// The networks, by the last number of the address 127.9.0.x that stands for a device on each.
type Place = (&'static str, bool, Box<dyn Fn() -> Sight>);
fn networks() -> Vec<Place> {
    vec![
        ("a device on the home network", true, Box::new(|| sight(HOME, "192.168.1.20"))),
        ("a VPN's far end", false, Box::new(|| sight(VPN, "10.8.0.20"))),
        ("a VPN's far end with an address of the home network", false, Box::new(|| sight(VPN, "192.168.1.20"))),
        ("a VPN's far end with its own address, asking for the home network's", false, Box::new(|| sight(HOME, "10.8.0.20"))),
        ("100.64.0.0/10, on a real card", false, Box::new(|| on(card(HOME, true, "100.64.0.10", 10), "100.64.0.1", "100.64.0.20"))),
        ("the gateway", false, Box::new(|| sight(HOME, "192.168.1.1"))),
        ("another subnet behind the router", false, Box::new(|| sight(HOME, "192.168.2.20"))),
        ("a program on this computer, by its home address", false, Box::new(|| sight(HOME, "192.168.1.10"))),
        ("a public address in the card's own subnet", false, Box::new(|| on(card(HOME, true, "203.0.113.10", 24), "203.0.113.1", "203.0.113.20"))),
        ("a card whose subnet is the whole world", false, Box::new(|| on(card(HOME, true, "192.168.1.10", 0), "192.168.1.1", "10.1.2.3"))),
        ("a card the system doesn't know", false, Box::new(|| sight(9, "192.168.1.20"))),
        ("IPv6", false, Box::new(|| sight(HOME, "fe80::20"))),
        ("two devices on a phone's hotspot", true, Box::new(|| on(card(HOME, true, "192.168.43.10", 24), "192.168.43.1", "192.168.43.20"))),
        ("a cable between the two, with no router", true, Box::new(|| on(card(HOME, true, "169.254.7.10", 16), "0.0.0.0", "169.254.9.20"))),
        ("the home network, written as IPv6", true, Box::new(|| sight(HOME, "::ffff:192.168.1.20"))),
        ("an address of the home network that lies behind another box", false, Box::new(|| Sight { beside: false, ..sight(HOME, "192.168.1.40") })),
    ]
}

/// Their names, and whether a device there is near.
pub fn places() -> Vec<(&'static str, bool)> { networks().into_iter().map(|n| (n.0, n.1)).collect() }

/// How often a device at 127.9.2.x, which is never near, was looked at. One test's alone.
pub static LOOKS: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);

/// In a test program alone: 127.9.0.x is a device on network x, and the rest of this computer is near.
pub fn pretended(peer: IpAddr) -> Option<bool> {
    if peer.to_string().starts_with("127.9.7.") {
        std::thread::sleep(std::time::Duration::from_secs(4)); // a system that hangs
    }
    match peer {
        IpAddr::V4(v) if v.octets()[..3] == [127, 9, 0] => Some(rule(&networks()[v.octets()[3] as usize].2())),
        IpAddr::V4(v) if v.octets()[..3] == [127, 9, 2] => {
            LOOKS.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
            Some(false)
        }
        IpAddr::V4(v) if v.octets()[..3] == [127, 9, 1] => None, // the system's own word, and the rule on it
        ip if ip.is_loopback() => Some(true),
        _ => None,
    }
}

#[test]
fn only_a_device_on_the_home_network_is_near() {
    for (what, near, s) in networks() {
        assert_eq!(rule(&s()), near, "{what}");
    }
}

#[test]
fn the_address_shown_is_the_home_networks_even_with_a_vpn_up() {
    let s = sight(HOME, "192.168.1.20");
    let shown = |from: Option<&str>| at_home(&s.cards, &s.gateways, from.map(ip));
    for from in [None, Some("10.8.0.1"), Some("192.168.1.10")] {
        assert_eq!(shown(from), Some(ip("192.168.1.10")), "{from:?}");
    }
    // Two real cards: the one the system sends from, else the one with the router.
    let two = [card(3, true, "192.168.7.2", 24), card(HOME, true, "192.168.1.10", 24)];
    assert_eq!(at_home(&two, &s.gateways, Some(ip("192.168.7.2"))), Some(ip("192.168.7.2")));
    assert_eq!(at_home(&two, &s.gateways, None), Some(ip("192.168.1.10")));
    assert_eq!(at_home(&s.cards[2..], &[], Some(ip("10.8.0.1"))), None, "a VPN alone: nothing to pair over");
}

#[cfg(target_os = "linux")]
#[test]
fn what_linux_calls_a_card_is_real_only_when_it_is_hardware() {
    let (up, line) = (libc::IFF_UP as u32 | libc::IFF_BROADCAST as u32, libc::IFF_POINTOPOINT as u32);
    let dir = std::env::temp_dir().join(format!("openpmr-near-{}", std::process::id()));
    // name, type, device, tun_flags, uevent, flags: one thing wrong at a time
    for (what, real, kind, device, tun, says, flags) in [
        ("cable", true, "1", true, false, "INTERFACE=x\n", up),
        ("Wi-Fi", true, "1", true, false, "DEVTYPE=wlan\nINTERFACE=x\n", up),
        ("a tunnel of type 65534", false, "65534", true, false, "", up),
        ("a tap", false, "1", true, true, "", up),
        ("a line to one other end", false, "1", true, false, "", up | line),
        ("a bridge, or a container's card", false, "1", false, false, "DEVTYPE=bridge\n", up),
        ("a mobile network's modem", false, "1", true, false, "DEVTYPE=wwan\n", up),
        ("this computer itself", false, "1", true, false, "", up | libc::IFF_LOOPBACK as u32),
    ] {
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("type"), format!("{kind}\n")).unwrap();
        std::fs::write(dir.join("uevent"), says).unwrap();
        if device {
            std::fs::create_dir(dir.join("device")).unwrap();
        }
        if tun {
            std::fs::write(dir.join("tun_flags"), "0x1002\n").unwrap();
        }
        let is = system::real(&dir, flags);
        std::fs::remove_dir_all(&dir).unwrap();
        assert_eq!(is, real, "{what}");
    }
    assert!(!system::real(&dir, up), "a card the system says nothing of");
}

#[cfg(target_os = "linux")]
#[test]
fn the_gateways_are_read_and_the_kernel_says_which_card_a_line_came_in_on() {
    let table = "Iface\tDestination\tGateway \tFlags\nwlan0\t00000000\t0101A8C0\t0003\nwlan0\t0001A8C0\t00000000\t0001\ntun0\t0000000A\t0100080A\t0003\n";
    assert_eq!(system::gateways(table), [ip("192.168.1.1"), ip("10.8.0.1")]);
    let l = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
    let c = TcpStream::connect(l.local_addr().unwrap()).unwrap();
    let (a, _) = l.accept().unwrap();
    let (cards, _) = system::cards().unwrap();
    let lo = cards.iter().find(|c| c.nets.iter().any(|n| n.0.is_loopback())).unwrap();
    assert_eq!((system::came_in_on(&a, &cards), lo.real), (Some(lo.no), false));
    assert_eq!(system::came_in_on(&c, &cards), None, "the end that called has none, and isn't guessed at");
}

#[cfg(target_os = "linux")]
#[test]
fn a_neighbour_is_one_the_kernel_found_on_a_real_card() {
    let no = unsafe { libc::if_nametoindex(c"lo".as_ptr()) };
    let table = |kind: &str, flags: &str, card: &str| format!("IP address       HW type     Flags       HW address            Mask     Device\n192.168.1.20     {kind}         {flags}         02:00:00:00:00:01     *        {card}\n");
    // the one card that every computer has stands for the home's
    let listed = |t: &str, peer: &str, real: bool| system::listed(t, peer.parse().unwrap(), &[card(no, real, "192.168.1.10", 24)]);
    let good = table("0x1", "0x2", "lo");
    assert!(listed(&good, "192.168.1.20", true) && listed(&good, "::ffff:192.168.1.20", true));
    assert!(!listed(&good, "192.168.1.40", true), "one that isn't on the list");
    assert!(!listed(&good, "192.168.1.20", false), "on a card that isn't real");
    assert!(!listed(&good, "fe80::20", true));
    assert!(!listed(&table("0x1", "0x0", "lo"), "192.168.1.20", true), "looked for, and not found");
    assert!(!listed(&table("0x20", "0x2", "lo"), "192.168.1.20", true), "not an Ethernet address");
    assert!(!listed(&table("0x1", "0x2", "gone0"), "192.168.1.20", true), "a card that is gone");
    assert!(!listed("", "192.168.1.20", true) && !listed(&good[..good.find("192").unwrap()], "192.168.1.20", true), "an empty list says no");
    assert!(!system::beside("127.0.0.1".parse().unwrap(), &system::cards().unwrap().0), "the kernel's own list");
}

#[cfg(target_os = "linux")]
#[test]
fn an_old_neighbour_that_lies_behind_a_gateway_now_is_none() {
    let table = |more: &str| format!("Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\neth0\t00000000\t0101A8C0\t0003\t0\t0\t100\t00000000\t0\t0\t0\neth0\t0001A8C0\t00000000\t0001\t0\t0\t100\t00FFFFFF\t0\t0\t0\n{more}");
    let straight = |more: &str, peer: &str| system::straight(&table(more), peer.parse().unwrap());
    assert!(straight("", "192.168.1.40") && straight("", "::ffff:192.168.1.40"));
    assert!(!straight("", "10.0.0.5"), "over the default gateway alone");
    assert!(!straight("", "fe80::20"));
    let behind = "eth0\t2801A8C0\t0101A8C0\t0007\t0\t0\t0\tFFFFFFFF\t0\t0\t0\n";
    assert!(!straight(behind, "192.168.1.40") && straight(behind, "192.168.1.41"), "a way of its own, over the router");
    let wifi = "wlan0\t0001A8C0\t00000000\t0001\t0\t0\t600\t00FFFFFF\t0\t0\t0\n";
    assert!(straight(wifi, "192.168.1.40"), "cable and Wi-Fi on one network");
    assert!(!straight(&wifi.replace("\t00000000\t0001", "\t0101A8C0\t0003"), "192.168.1.40"), "the other way there goes over a gateway");
    assert!(!system::straight("", "192.168.1.40".parse().unwrap()), "a list that says nothing");
}

/// What `near` itself makes of the system's word, with no network made up: this computer is never near.
#[cfg(target_os = "linux")]
#[test]
fn the_look_ends_in_the_rule() {
    let l = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
    let k = socket2::Socket::new(socket2::Domain::IPV4, socket2::Type::STREAM, None).unwrap();
    k.bind(&std::net::SocketAddr::from(([127, 9, 1, 1], 0)).into()).unwrap();
    k.connect(&l.local_addr().unwrap().into()).unwrap();
    assert!(!near(&l.accept().unwrap().0));
}

/// The rule takes a connection and nothing else, and the program has no words, settings or build options near it.
#[test]
fn nothing_turns_the_rule_off() {
    let _: (fn(&TcpStream) -> bool, fn(&TcpStream) -> bool) = (near, reached);
    let src = include_str!("near.rs");
    for word in ["env", "args", "feature", "debug_assertions", "Config", "static ", "Mutex", "Atomic", "unwrap_or(true)", "map_or(true"] {
        assert!(!src.contains(word), "near.rs: {word}");
    }
    // Every answer of the system goes into the rule as it came.
    let asked = "let beside = system::beside(peer, &cards);\n    rule(&Sight { cards, gateways, card, peer, beside })";
    assert_eq!((src.matches(asked).count(), src.matches("rule(").count(), src.matches("Sight {").count()), (2, 3, 3));
    assert_eq!(src.matches("is_loopback()").count(), 1, "only the device lets an address inside this computer pass, never the home");
    // The tests' own way in, in each of the two and nowhere else, and gone from every other program.
    assert_eq!((src.matches("tests::").count(), src.matches("#[cfg(test)]\n    if let Some(yes) = tests::pretended(peer) {").count()), (2, 2));
    // The one build option there is, the owner's first test from away (far/once.rs), pairs by another way and never asks
    // this rule: this file doesn't know it (above), and remote.rs has it at one place, which brings in a file of its own.
    // (the whole table, whatever empty lines are in it; an optional dependency without "dep:" would be an option too)
    let options = |toml: &str| toml.split_once("[features]\n").map_or(String::new(), |t| t.1.split("\n[").next().unwrap().lines().filter(|l| !l.is_empty() && !l.starts_with('#')).collect::<Vec<_>>().join("\n"));
    let tomls = [include_str!("../Cargo.toml"), include_str!("../../connector/Cargo.toml"), include_str!("../../Cargo.toml")];
    assert_eq!(tomls.map(|t| t.matches("optional").count()), [1, 0, 0]);
    let all = tomls.map(options);
    assert_eq!(all, ["away-test = [\"dep:curve25519-dalek\"]", "away-test = [\"openpmr-link/away-test\"]", ""], "a build option could reach the rule");
    let remote = include_str!("remote.rs");
    assert_eq!((remote.matches("feature = ").count(), remote.matches("#[cfg(feature = \"away-test\")]\n#[path = \"remote_once.rs\"]\nmod once;\n").count()), (1, 1));
    // the two places that ask it, each with what it does with the answer; the option's one other word in road.rs only refuses
    let road = include_str!("road.rs");
    assert_eq!(remote.matches("    let near = crate::near::near(&tcp);\n").count(), 1);
    assert_eq!(road.matches("    let tcp = knock(address)?;\n    if !near::reached(&tcp) {\n        return Err(never(near::APART));\n    }\n").count(), 1);
    assert_eq!((road.matches("feature = ").count(), road.matches("    #[cfg(feature = \"away-test\")]\n    if !std::fs::canonicalize(path)").count()), (1, 1));
    let other = include_str!("remote_once.rs");
    assert!(!other.contains("near") && !other.contains("new_code") && !other.contains("doors"));
}
