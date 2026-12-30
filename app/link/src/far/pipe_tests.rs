use super::*;
use std::io::{Read, Write};

#[tokio::test]
async fn the_pipe_takes_only_its_own_connection() {
    let door = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let at = door.local_addr().unwrap();
    let mut early = TcpStream::connect(at).unwrap(); // another program, there first
    let (mut link, mut tcp) = ours(door).await.unwrap();
    assert!(TcpStream::connect(at).is_err(), "and the port is shut");
    tcp.write_all(b"in").await.unwrap();
    let mut b = [0; 2];
    link.read_exact(&mut b).unwrap();
    assert_eq!(&b, b"in");
    link.write_all(b"ut").unwrap();
    tcp.read_exact(&mut b).await.unwrap();
    assert_eq!(&b, b"ut");
    early.set_read_timeout(Some(std::time::Duration::from_secs(2))).unwrap();
    assert!(matches!(early.read(&mut b), Ok(0) | Err(_)), "the other one heard nothing");
}
