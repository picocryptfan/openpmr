//! Pairing happens at home only: a new device gets in when it is on the same home network as the computer that shows the
//! code (docs/reports/remote-link.md, "Pairing at home only"). The rule is fixed: no setting, argument or build option
//! changes it, and what can't be found out counts as "not near". A device that is paired already isn't asked.
//!
//! Near means all of these: the other end has an address of a home network (192.168, 10, 172.16 to 172.31, 169.254) in
//! the subnet of the card its connection came in on; that card is Ethernet or Wi-Fi hardware, which no VPN's card is;
//! the other end lies beside such a card, with a hardware address in the system's list of neighbours, and not behind another
//! computer or a router; and it isn't this computer's gateway, since some routers put their own address on what they pass in, nor
//! this computer itself, where a program could be passing on a line from anywhere.
use std::net::{IpAddr, Ipv4Addr, TcpStream};

/// Why a pairing was refused at the device's end, and what to do.
pub const APART: &str = "Both devices have to be on the same home network to pair. Put this device on the Wi-Fi or cable network of the computer at home, with no VPN in between, and type the address and the code its app shows there. If both are on it already, one of them may reach it through a virtual switch or a network bridge, as computers with virtual machines do: pairing needs a plain Wi-Fi or cable connection.";

/// A network card with its IPv4 addresses and the length of each one's subnet.
struct Card {
    no: u32,
    /// Ethernet or Wi-Fi, and hardware.
    real: bool,
    nets: Vec<(Ipv4Addr, u8)>,
}

/// What is known of a connection: this computer's cards and gateways, the card it came in on, the other end, and whether
/// that is a neighbour on a real card.
struct Sight {
    cards: Vec<Card>,
    gateways: Vec<Ipv4Addr>,
    card: u32,
    peer: IpAddr,
    beside: bool,
}

fn v4(ip: IpAddr) -> Option<Ipv4Addr> {
    match ip {
        IpAddr::V4(v) => Some(v),
        IpAddr::V6(v) => v.to_ipv4_mapped(), // the server listens on IPv4 only
    }
}

/// Whether `ip` lies in the subnet of `at`. One of 4 billion or of 2 addresses is no home network's.
fn within(ip: Ipv4Addr, at: Ipv4Addr, bits: u8) -> bool { (8..=30).contains(&bits) && (u32::from(ip) ^ u32::from(at)) >> (32 - bits) == 0 }

fn rule(s: &Sight) -> bool {
    let (Some(peer), Some(card)) = (v4(s.peer), s.cards.iter().find(|c| c.no == s.card)) else { return false };
    let mine = s.cards.iter().flat_map(|c| &c.nets).any(|n| n.0 == peer);
    // is_private leaves out 100.64.0.0/10, which private networks over the internet use, and so do providers
    (peer.is_private() || peer.is_link_local()) && s.beside && card.real && card.nets.iter().any(|n| within(peer, n.0, n.1)) && !s.gateways.contains(&peer) && !mine
}

/// At home: whether the device at the other end of `tcp`, a connection this computer took, is near.
pub fn near(tcp: &TcpStream) -> bool {
    let Ok(peer) = tcp.peer_addr().map(|a| a.ip()) else { return false };
    #[cfg(test)]
    if let Some(yes) = tests::pretended(peer) {
        return yes;
    }
    let Some((cards, gateways)) = system::cards() else { return false };
    let Some(card) = system::came_in_on(tcp, &cards) else { return false };
    let beside = system::beside(peer, &cards);
    rule(&Sight { cards, gateways, card, peer, beside })
}

/// At the device, before it sends a code: whether the computer it reached is near, so that the person hears why it can't
/// pair. An address inside this computer passes here; the computer at home, whose word counts, refuses it (`near`).
pub fn reached(tcp: &TcpStream) -> bool {
    let (Ok(peer), Ok(me)) = (tcp.peer_addr().map(|a| a.ip()), tcp.local_addr().map(|a| a.ip())) else { return false };
    #[cfg(test)]
    if let Some(yes) = tests::pretended(peer) {
        return yes;
    }
    if peer.is_loopback() {
        return true;
    }
    let Some((cards, gateways)) = system::cards() else { return false };
    let Some(card) = with(&cards, me) else { return false };
    let beside = system::beside(peer, &cards);
    rule(&Sight { cards, gateways, card, peer, beside })
}

/// The network card that leads out of the home without any VPN: real, with a gateway in one of its own subnets. The
/// first one the system lists; None when there is none, or when the system doesn't say.
pub fn way_out() -> Option<u32> {
    let (cards, gateways) = system::cards()?;
    leads_out(&cards, &gateways)
}
fn leads_out(cards: &[Card], gateways: &[Ipv4Addr]) -> Option<u32> {
    cards.iter().find(|c| c.real && c.nets.iter().any(|n| gateways.iter().any(|g| within(*g, n.0, n.1)))).map(|c| c.no)
}
/// Whether a VPN carries this computer's way out: `sent_from`, the address the system sends from, is on a card that isn't
/// a real one, while a real one leads out of the home.
pub fn vpn(sent_from: Option<IpAddr>) -> bool {
    let (Some((cards, gateways)), Some(me)) = (system::cards(), sent_from) else { return false };
    by_vpn(&cards, &gateways, me)
}
fn by_vpn(cards: &[Card], gateways: &[Ipv4Addr], me: IpAddr) -> bool {
    let no = with(cards, me);
    leads_out(cards, gateways).is_some() && cards.iter().any(|c| Some(c.no) == no && !c.real)
}
/// Everything this socket sends goes out by that card, whatever a VPN has put in front of it.
pub fn keep_to(s: &std::net::UdpSocket, card: u32) -> std::io::Result<()> { system::keep_to(s, card) }

/// The card that has the address `me`.
fn with(cards: &[Card], me: IpAddr) -> Option<u32> {
    let me = v4(me)?;
    cards.iter().find(|c| c.nets.iter().any(|n| n.0 == me)).map(|c| c.no)
}

/// This computer's address on its home network, for a person to type at the device: `sent_from`, the one the system sends
/// from, unless that is a VPN's. None: no card that a device could pair over.
pub fn address(sent_from: Option<IpAddr>) -> Option<Ipv4Addr> {
    let (cards, gateways) = system::cards()?;
    at_home(&cards, &gateways, sent_from.and_then(v4))
}

fn at_home(cards: &[Card], gateways: &[Ipv4Addr], sent_from: Option<Ipv4Addr>) -> Option<Ipv4Addr> {
    let nets: Vec<_> = cards.iter().filter(|c| c.real).flat_map(|c| &c.nets).filter(|n| n.0.is_private() || n.0.is_link_local()).collect();
    let first = |f: &dyn Fn(&(Ipv4Addr, u8)) -> bool| nets.iter().find(|n| f(n)).map(|n| n.0);
    first(&|n| Some(n.0) == sent_from).or_else(|| first(&|n| gateways.iter().any(|g| within(*g, n.0, n.1)))).or_else(|| first(&|_| true))
}

#[cfg(target_os = "linux")]
mod system {
    use super::{v4, Card};
    use std::ffi::CStr;
    use std::mem::{size_of, size_of_val, zeroed};
    use std::net::{IpAddr, Ipv4Addr, TcpStream};
    use std::os::fd::AsRawFd;
    use std::path::Path;

    /// The cards that have an IPv4 address, and the gateways. None: the system doesn't say.
    pub fn cards() -> Option<(Vec<Card>, Vec<Ipv4Addr>)> {
        let mut cards: Vec<Card> = Vec::new();
        let mut list = std::ptr::null_mut();
        // SAFETY: getifaddrs fills `list`, which is read until freeifaddrs; an address of family AF_INET is a sockaddr_in.
        unsafe {
            if libc::getifaddrs(&mut list) != 0 {
                return None;
            }
            let mut at = list;
            while let Some(a) = at.as_ref() {
                at = a.ifa_next;
                if a.ifa_addr.is_null() || a.ifa_netmask.is_null() || i32::from((*a.ifa_addr).sa_family) != libc::AF_INET {
                    continue;
                }
                let ip = |s: *const libc::sockaddr| Ipv4Addr::from(u32::from_be((*s.cast::<libc::sockaddr_in>()).sin_addr.s_addr));
                let net = (ip(a.ifa_addr), u32::from(ip(a.ifa_netmask)).leading_ones() as u8);
                // a second address may carry a label, "eth0:1"
                let label = CStr::from_ptr(a.ifa_name).to_string_lossy();
                let name = label.split(':').next().unwrap_or_default();
                let Ok(c_name) = std::ffi::CString::new(name) else { continue };
                let no = libc::if_nametoindex(c_name.as_ptr());
                match cards.iter_mut().find(|c| c.no == no) {
                    _ if no == 0 => {}
                    Some(c) => c.nets.push(net),
                    None => cards.push(Card { no, real: real(&Path::new("/sys/class/net").join(name), a.ifa_flags), nets: vec![net] }),
                }
            }
            libc::freeifaddrs(list);
        }
        Some((cards, gateways(&std::fs::read_to_string("/proc/net/route").ok()?)))
    }

    /// Ethernet or Wi-Fi (both type 1) and hardware, from the card's folder in /sys: a tunnel (tun_flags), a bridge and a
    /// container's card (no `device`), a line to one other end and a mobile network's modem aren't.
    pub fn real(dir: &Path, flags: u32) -> bool {
        let word = |f: &str| std::fs::read_to_string(dir.join(f)).unwrap_or_default();
        flags & (libc::IFF_POINTOPOINT | libc::IFF_LOOPBACK) as u32 == 0
            && word("type").trim() == "1"
            && dir.join("device").exists()
            && !dir.join("tun_flags").exists()
            && !word("uevent").lines().any(|l| l == "DEVTYPE=wwan")
    }

    /// From /proc/net/route: the third column of each route whose flags have 2 (RTF_GATEWAY).
    pub fn gateways(table: &str) -> Vec<Ipv4Addr> {
        let hex = |s: &str| u32::from_str_radix(s, 16).ok();
        let one = |l: &str| {
            let f: Vec<&str> = l.split_whitespace().collect();
            (hex(f.get(3)?)? & 2 != 0).then_some(Ipv4Addr::from(hex(f.get(2)?)?.to_ne_bytes()))
        };
        table.lines().skip(1).filter_map(one).collect()
    }

    /// SO_BINDTODEVICE, which an ordinary program may use since Linux 5.7.
    pub fn keep_to(s: &std::net::UdpSocket, card: u32) -> std::io::Result<()> {
        let mut name = [0 as libc::c_char; libc::IF_NAMESIZE];
        // SAFETY: if_indextoname fills at most IF_NAMESIZE bytes, and setsockopt reads no more than that.
        unsafe {
            if libc::if_indextoname(card, name.as_mut_ptr()).is_null()
                || libc::setsockopt(s.as_raw_fd(), libc::SOL_SOCKET, libc::SO_BINDTODEVICE, name.as_ptr().cast(), libc::IF_NAMESIZE as libc::socklen_t) != 0
            {
                return Err(std::io::Error::last_os_error());
            }
        }
        Ok(())
    }

    /// Whether the other end is a neighbour on a real card. Both ends of a TCP connection have had to find each other by
    /// then, so a device on the same network is always on the list; a list that can't be read or is empty says no.
    pub fn beside(peer: IpAddr, cards: &[Card]) -> bool {
        let says = |f: &str| std::fs::read_to_string(f).unwrap_or_default();
        listed(&says("/proc/net/arp"), peer, cards) && straight(&says("/proc/net/route"), peer)
    }

    /// From /proc/net/route (card, address, gateway, flags, .., mask): whether this computer's own way to the other end goes
    /// over no gateway (flag 2) and isn't barred (flag 0x200). The list of neighbours keeps an address for hours after its
    /// device has left, and it may lie behind another box by now.
    pub fn straight(table: &str, peer: IpAddr) -> bool {
        let Some(peer) = v4(peer).map(u32::from) else { return false };
        let hex = |s: Option<&&str>| u32::from_str_radix(s?, 16).ok();
        let way = |l: &str| {
            let f: Vec<&str> = l.split_whitespace().collect();
            let (to, flags, mask) = (u32::from_be(hex(f.get(1))?), hex(f.get(3))?, u32::from_be(hex(f.get(7))?));
            (peer & mask == to).then_some((mask, flags & 0x202 == 0))
        };
        // of the ways that lead there the narrowest is taken; with two as narrow, both have to be straight
        let ways: Vec<_> = table.lines().skip(1).filter_map(way).collect();
        ways.iter().map(|w| w.0).max().is_some_and(|m| ways.iter().all(|w| w.0 != m || w.1))
    }

    /// From /proc/net/arp (address, type, flags, hardware address, mask, card): an Ethernet address that was found (flag 2).
    /// An address behind another box has no line of its own there: the kernel looks for that box instead.
    pub fn listed(table: &str, peer: IpAddr, cards: &[Card]) -> bool {
        let no = |name: &str| std::ffi::CString::new(name).map_or(0, |n| unsafe { libc::if_nametoindex(n.as_ptr()) }); // SAFETY: a C string
        let hex = |s: &str| u32::from_str_radix(s.trim_start_matches("0x"), 16).unwrap_or(0);
        table.lines().skip(1).map(|l| l.split_whitespace().collect::<Vec<_>>()).any(|f| {
            let &[ip, kind, flags, _, _, card] = f.as_slice() else { return false };
            ip.parse().ok() == v4(peer) && hex(kind) == 1 && hex(flags) & 2 != 0 && cards.iter().any(|c| c.real && c.no == no(card))
        })
    }

    /// The card the connection's own packets came in on, as the kernel kept it, whichever of this computer's addresses
    /// they asked for: a VPN's far end that asks for the home network's address still came in on the VPN's card.
    pub fn came_in_on(tcp: &TcpStream, _: &[Card]) -> Option<u32> {
        let (fd, on) = (tcp.as_raw_fd(), 1 as libc::c_int);
        let mut b = [0u64; 32];
        let mut len = size_of_val(&b) as libc::socklen_t;
        // SAFETY: both calls get the true size of what they read or fill, and the control messages lie in `b`.
        unsafe {
            if libc::setsockopt(fd, libc::IPPROTO_IP, libc::IP_PKTINFO, (&on as *const libc::c_int).cast(), size_of_val(&on) as libc::socklen_t) != 0
                || libc::getsockopt(fd, libc::IPPROTO_IP, libc::IP_PKTOPTIONS, b.as_mut_ptr().cast(), &mut len) != 0
            {
                return None;
            }
            let mut m: libc::msghdr = zeroed();
            m.msg_control = b.as_mut_ptr().cast();
            m.msg_controllen = len as _;
            let c = libc::CMSG_FIRSTHDR(&m).as_ref()?;
            let whole = c.cmsg_len as usize >= libc::CMSG_LEN(size_of::<libc::in_pktinfo>() as u32) as usize;
            if c.cmsg_level != libc::IPPROTO_IP || c.cmsg_type != libc::IP_PKTINFO || !whole {
                return None;
            }
            let info: libc::in_pktinfo = libc::CMSG_DATA(c).cast::<libc::in_pktinfo>().read_unaligned();
            u32::try_from(info.ipi_ifindex).ok().filter(|n| *n != 0)
        }
    }
}

#[cfg(windows)]
mod system {
    use super::{v4, with, Card};
    use std::net::{IpAddr, Ipv4Addr, TcpStream};
    use windows_sys::Win32::Foundation::{ERROR_BUFFER_OVERFLOW, ERROR_SUCCESS};
    use windows_sys::Win32::NetworkManagement::IpHelper::*;
    use windows_sys::Win32::Networking::WinSock::{setsockopt, NlnsProbe, AF_INET, IN_ADDR, IN_ADDR_0, IPPROTO_IP, IP_UNICAST_IF, SOCKADDR_IN, SOCKADDR_INET, SOCKET, SOCKET_ADDRESS};

    /// SAFETY: `a` is one the system filled.
    unsafe fn ip(a: &SOCKET_ADDRESS) -> Option<Ipv4Addr> {
        let s = a.lpSockaddr.cast::<SOCKADDR_IN>().as_ref()?;
        (s.sin_family == AF_INET).then(|| Ipv4Addr::from(u32::from_be(s.sin_addr.S_un.S_addr)))
    }

    /// The cards that have an IPv4 address, and the gateways. None: the system doesn't say.
    pub fn cards() -> Option<(Vec<Card>, Vec<Ipv4Addr>)> {
        let flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
        let mut len = 16 * 1024u32;
        // The list can grow between two calls: a few tries.
        for _ in 0..4 {
            let mut b = vec![0u64; len as usize / 8 + 1];
            len = b.len() as u32 * 8;
            // SAFETY: `b` has `len` bytes, aligned for the list, which points into it and is read before it goes.
            unsafe {
                let first: *mut IP_ADAPTER_ADDRESSES_LH = b.as_mut_ptr().cast();
                match GetAdaptersAddresses(AF_INET as u32, flags, std::ptr::null(), first, &mut len) {
                    ERROR_SUCCESS => return Some(walk(first)),
                    ERROR_BUFFER_OVERFLOW => {}
                    _ => return None,
                }
            }
        }
        None
    }

    /// SAFETY: `at` is GetAdaptersAddresses' list.
    unsafe fn walk(mut at: *const IP_ADAPTER_ADDRESSES_LH) -> (Vec<Card>, Vec<Ipv4Addr>) {
        let (mut cards, mut gateways) = (Vec::new(), Vec::new());
        while let Some(a) = at.as_ref() {
            at = a.Next;
            let mut row = MIB_IF_ROW2 { InterfaceLuid: a.Luid, ..Default::default() };
            if GetIfEntry2(&mut row) != ERROR_SUCCESS {
                continue;
            }
            let mut nets = Vec::new();
            let mut u = a.FirstUnicastAddress as *const IP_ADAPTER_UNICAST_ADDRESS_LH;
            while let Some(x) = u.as_ref() {
                nets.extend(ip(&x.Address).map(|i| (i, x.OnLinkPrefixLength)));
                u = x.Next;
            }
            let mut g = a.FirstGatewayAddress as *const IP_ADAPTER_GATEWAY_ADDRESS_LH;
            while let Some(x) = g.as_ref() {
                gateways.extend(ip(&x.Address));
                g = x.Next;
            }
            // The first of InterfaceAndOperStatusFlags is HardwareInterface.
            let real = matches!(a.IfType, IF_TYPE_ETHERNET_CSMACD | IF_TYPE_IEEE80211) && row.InterfaceAndOperStatusFlags._bitfield & 1 != 0;
            cards.push(Card { no: row.InterfaceIndex, real, nets });
        }
        (cards, gateways)
    }

    /// IP_UNICAST_IF: the card's number, in network byte order.
    pub fn keep_to(s: &std::net::UdpSocket, card: u32) -> std::io::Result<()> {
        use std::os::windows::io::AsRawSocket;
        let no = card.to_be();
        // SAFETY: it reads the four bytes of `no`.
        let r = unsafe { setsockopt(s.as_raw_socket() as SOCKET, IPPROTO_IP, IP_UNICAST_IF, (&no as *const u32).cast(), 4) };
        if r == 0 { Ok(()) } else { Err(std::io::Error::last_os_error()) }
    }

    /// Whether the other end is a neighbour on a real card, by the system's list: a hardware address that was found (the
    /// states from Probe up; before it are Unreachable and Incomplete). A list that can't be read says no.
    pub fn beside(peer: IpAddr, cards: &[Card]) -> bool {
        let Some(peer) = v4(peer) else { return false };
        let mut list: *mut MIB_IPNET_TABLE2 = std::ptr::null_mut();
        // SAFETY: the system fills `list` with NumEntries rows of the family asked for, read before FreeMibTable.
        unsafe {
            if GetIpNetTable2(AF_INET, &mut list) != ERROR_SUCCESS || list.is_null() {
                return false;
            }
            let rows = std::slice::from_raw_parts(std::ptr::addr_of!((*list).Table).cast::<MIB_IPNET_ROW2>(), (*list).NumEntries as usize);
            let found = rows.iter().any(|r| {
                Ipv4Addr::from(u32::from_be(r.Address.Ipv4.sin_addr.S_un.S_addr)) == peer
                    && r.State >= NlnsProbe
                    && r.PhysicalAddressLength == 6
                    && r.PhysicalAddress[..6] != [0; 6]
                    && cards.iter().any(|c| c.real && c.no == r.InterfaceIndex)
            });
            FreeMibTable(list.cast());
            found && straight(peer)
        }
    }

    /// Whether this computer's own way to the other end goes over no gateway: the next hop is all zeros then. The list of
    /// neighbours may keep an address whose device has left. What the system doesn't say counts as no.
    fn straight(peer: Ipv4Addr) -> bool {
        let to = SOCKADDR_INET {
            Ipv4: SOCKADDR_IN {
                sin_family: AF_INET,
                sin_port: 0,
                sin_addr: IN_ADDR { S_un: IN_ADDR_0 { S_addr: u32::from(peer).to_be() } },
                sin_zero: [0; 8],
            },
        };
        let (mut way, mut from) = (MIB_IPFORWARD_ROW2::default(), SOCKADDR_INET::default());
        // SAFETY: it reads `to` and fills the other two; a next hop of family AF_INET is a SOCKADDR_IN.
        unsafe {
            GetBestRoute2(std::ptr::null(), 0, std::ptr::null(), &to, 0, &mut way, &mut from) == ERROR_SUCCESS
                && way.NextHop.si_family == AF_INET
                && way.NextHop.Ipv4.sin_addr.S_un.S_addr == 0
        }
    }

    /// The card that has the address the connection asked for, which is the one it came in on unless this computer passes
    /// packets on; so the way back to the other end must lie over that card too.
    pub fn came_in_on(tcp: &TcpStream, cards: &[Card]) -> Option<u32> {
        let card = with(cards, tcp.local_addr().ok()?.ip())?;
        let peer = v4(tcp.peer_addr().ok()?.ip())?;
        let mut back = 0u32;
        // SAFETY: it fills `back`.
        let r = unsafe { GetBestInterface(u32::from(peer).to_be(), &mut back) };
        (r == ERROR_SUCCESS && back == card).then_some(card)
    }
}

/// Elsewhere nothing says what a card is: no device pairs with such a computer, or from it.
#[cfg(not(any(target_os = "linux", windows)))]
mod system {
    use super::Card;
    use std::net::{IpAddr, Ipv4Addr, TcpStream};
    pub fn beside(_: IpAddr, _: &[Card]) -> bool { false }
    pub fn cards() -> Option<(Vec<Card>, Vec<Ipv4Addr>)> { None }
    pub fn keep_to(_: &std::net::UdpSocket, _: u32) -> std::io::Result<()> { Err(std::io::ErrorKind::Unsupported.into()) }
    pub fn came_in_on(_: &TcpStream, _: &[Card]) -> Option<u32> { None }
}

#[cfg(test)]
#[path = "near_tests.rs"]
pub mod tests;
