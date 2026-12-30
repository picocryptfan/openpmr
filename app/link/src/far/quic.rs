//! QUIC between the two ends, each with its own certificate (remote.rs's `Own`) and the other's pinned: at home only a
//! device that is on the list for this road gets through TLS. Nothing to resume, no early data, and neither a name nor
//! a protocol's name in the opening message.
use super::gate::{Door, GUESTS};
use super::Allowed;
use crate::remote::{hex, provider, sha256, Own, Pin};
use quinn::crypto::rustls::{QuicClientConfig, QuicServerConfig};
use quinn::{ClientConfig, Connection, Endpoint, EndpointConfig, IdleTimeout, ServerConfig, TokioRuntime, TransportConfig, VarInt};
use rustls::client::danger::HandshakeSignatureValid;
use rustls::pki_types::{CertificateDer, UnixTime};
use rustls::server::danger::{ClientCertVerified, ClientCertVerifier};
use rustls::{CertificateError, DigitallySignedStruct, DistinguishedName, SignatureScheme};
use std::io;
use std::net::SocketAddr;
use std::sync::Arc;
use std::time::Duration;

/// A word when nothing else is sent: it keeps the routers' doors open. Three lost in a row end the line.
const KEEP: Duration = Duration::from_secs(15);
const IDLE: u32 = 50_000;
/// Sent and not yet acknowledged, at most: a longer queue would make the sound late (docs/reports/remote-sound.md).
const WINDOW: u32 = 16 * 1024;
/// A handshake may take this long.
pub const SHAKE: Duration = Duration::from_secs(5);

/// The question whether a certificate's SHA-256 (hex) may come in from away, asked at every handshake.
pub type May = Arc<dyn Fn(&str) -> bool + Send + Sync>;

struct Listed(May);
impl std::fmt::Debug for Listed {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result { f.write_str("Listed") }
}
impl ClientCertVerifier for Listed {
    fn root_hint_subjects(&self) -> &[DistinguishedName] { &[] }
    fn verify_client_cert(&self, end: &CertificateDer<'_>, _: &[CertificateDer<'_>], _: UnixTime) -> Result<ClientCertVerified, rustls::Error> {
        if (self.0)(&hex(&sha256(end.as_ref()))) { Ok(ClientCertVerified::assertion()) } else { Err(rustls::Error::InvalidCertificate(CertificateError::ApplicationVerificationFailure)) }
    }
    fn verify_tls12_signature(&self, _: &[u8], _: &CertificateDer<'_>, _: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        Err(rustls::Error::General("TLS 1.3 only".into()))
    }
    fn verify_tls13_signature(&self, m: &[u8], c: &CertificateDer<'_>, d: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls13_signature(m, c, d, &provider().signature_verification_algorithms)
    }
    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> { provider().signature_verification_algorithms.supported_schemes() }
}

fn transport(from_device: u32, from_home: u32) -> Arc<TransportConfig> {
    let mut t = TransportConfig::default();
    t.keep_alive_interval(Some(KEEP))
        .max_idle_timeout(Some(IdleTimeout::from(VarInt::from_u32(IDLE))))
        .max_concurrent_bidi_streams(from_device.into())
        .max_concurrent_uni_streams(from_home.into())
        .stream_receive_window((2 * WINDOW).into())
        .receive_window((3 * WINDOW).into())
        .send_window(WINDOW.into())
        .datagram_receive_buffer_size(None)
        .allow_spin(false);
    Arc::new(t)
}

pub(super) fn home_tls(own: &Own, may: May) -> io::Result<rustls::ServerConfig> {
    let (cert, key) = own.parts()?;
    let mut tls = rustls::ServerConfig::builder_with_provider(provider())
        .with_protocol_versions(&[&rustls::version::TLS13])
        .map_err(io::Error::other)?
        .with_client_cert_verifier(Arc::new(Listed(may)))
        .with_single_cert(vec![cert], key)
        .map_err(io::Error::other)?;
    tls.send_tls13_tickets = 0;
    tls.session_storage = Arc::new(rustls::server::NoServerSessionStorage {});
    tls.max_early_data_size = 0;
    Ok(tls)
}
pub(super) fn device_tls(own: &Own, pin: [u8; 32]) -> io::Result<rustls::ClientConfig> {
    let (cert, key) = own.parts()?;
    let mut tls = rustls::ClientConfig::builder_with_provider(provider())
        .with_protocol_versions(&[&rustls::version::TLS13])
        .map_err(io::Error::other)?
        .dangerous()
        .with_custom_certificate_verifier(Arc::new(Pin { want: Some(pin), p: provider() }))
        .with_client_auth_cert(vec![cert], key)
        .map_err(io::Error::other)?;
    tls.enable_sni = false;
    tls.enable_early_data = false;
    tls.resumption = rustls::client::Resumption::disabled();
    Ok(tls)
}

fn endpoint(door: &Arc<Door>, server: Option<ServerConfig>) -> io::Result<Endpoint> {
    let mut c = EndpointConfig::default();
    c.grease_quic_bit(false); // the gate knows a QUIC packet by that bit
    Endpoint::new_with_abstract_socket(c, server, door.clone(), Arc::new(TokioRuntime))
}

pub fn at_home(_: &Allowed, door: &Arc<Door>, own: &Own, may: May) -> io::Result<Endpoint> {
    let tls = QuicServerConfig::try_from(home_tls(own, may)?).map_err(io::Error::other)?;
    let mut s = ServerConfig::with_crypto(Arc::new(tls));
    // one line of sound and frames from the device, nothing else; the home may tell it something
    s.transport_config(transport(1, 0)).migration(false).max_incoming(GUESTS).incoming_buffer_size(16 * 1024).incoming_buffer_size_total(256 * 1024);
    let mut t = quinn::ValidationTokenConfig::default();
    t.sent(0);
    s.validation_token_config(t);
    endpoint(door, Some(s))
}
/// The device's end, and how it greets the one home with this pin.
pub fn away(_: &Allowed, door: &Arc<Door>, own: &Own, pin: [u8; 32]) -> io::Result<(Endpoint, ClientConfig)> {
    let tls = QuicClientConfig::try_from(device_tls(own, pin)?).map_err(io::Error::other)?;
    let mut c = ClientConfig::new(Arc::new(tls));
    c.transport_config(transport(0, 1));
    Ok((endpoint(door, None)?, c))
}

/// One try at an address, a handshake long.
pub async fn greet(e: &Endpoint, c: &ClientConfig, at: SocketAddr) -> Result<Connection, String> {
    let go = e.connect_with(c.clone(), at, "home").map_err(|e| e.to_string())?; // the name is never sent (enable_sni)
    tokio::time::timeout(SHAKE, go).await.map_err(|_| "no answer".to_string())?.map_err(|e| e.to_string())
}

/// SHA-256 of the certificate the other end showed.
pub fn shown(c: &Connection) -> Option<[u8; 32]> {
    let l = c.peer_identity()?.downcast::<Vec<CertificateDer<'static>>>().ok()?;
    l.first().map(|c| sha256(c.as_ref()))
}

#[cfg(test)]
#[path = "quic_tests.rs"]
mod tests;
