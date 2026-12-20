use hidapi::{HidApi, HidDevice};
use std::{
    thread,
    time::{Duration, Instant},
};
type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
const NAMES: [&str; 2] = ["MX Keys S", "MX Master 3"];
const IDS: [u16; 2] = [0xb378, 0xb023];
// Channels in the user-facing numbering, keyboard first.
const PC: [u8; 2] = [2, 1];
const MAC: [u8; 2] = [1, 3];
const HOME: [u8; 2] = if cfg!(target_os = "macos") { MAC } else { PC };
const AWAY: [u8; 2] = if cfg!(target_os = "macos") { PC } else { MAC };

fn packet(index: u8, op: u8, a: u8, b: u8) -> [u8; 20] {
    let mut p = [0; 20];
    p[..6].copy_from_slice(&[17, 255, index, op, a, b]);
    p
}
fn query(d: &HidDevice, p: [u8; 20]) -> Result<[u8; 64]> {
    if d.write(&p)? != 20 {
        return Err("short HID write".into());
    }
    let end = Instant::now() + Duration::from_millis(1500);
    while Instant::now() < end {
        let mut r = [0; 64];
        let n = d.read_timeout(&mut r, 200)?;
        if n >= 6 && r[..4] == p[..4] {
            return Ok(r);
        }
    }
    Err("no HID++ response".into())
}
struct Device {
    hid: HidDevice,
    index: u8,
    role: usize,
}
impl Device {
    fn open(role: usize) -> Result<Self> {
        let api = HidApi::new()?;
        let mut it = api.device_list().filter(|d| {
            d.vendor_id() == 0x46d
                && d.product_id() == IDS[role]
                && d.usage_page() == 0xff43
                && d.usage() == 0x202
        });
        let info = it.next().ok_or("Bluetooth interface unavailable")?;
        if it.next().is_some() {
            return Err("ambiguous device".into());
        }
        let hid = info.open_device(&api)?;
        let index = query(&hid, packet(0, 10, 0x18, 0x14))?[4];
        if index == 0 {
            return Err("missing ChangeHost".into());
        }
        let device = Self { hid, index, role };
        device.verify()?;
        Ok(device)
    }
    fn verify(&self) -> Result<()> {
        let r = query(&self.hid, packet(self.index, 10, 0, 0))?;
        if r[4] != 3 || r[5] != HOME[self.role] - 1 {
            return Err("unexpected current channel".into());
        }
        Ok(())
    }
    fn send(&self) -> Result<()> {
        self.verify()?;
        if self
            .hid
            .write(&packet(self.index, 0x1a, AWAY[self.role] - 1, 0))?
            != 20
        {
            return Err("short switch write".into());
        }
        println!("Requested {} channel {}", NAMES[self.role], AWAY[self.role]);
        Ok(())
    }
}
fn matches_switch(r: &[u8], idx: u8, from: u8, to: u8) -> bool {
    r.len() >= 6 && r[..6] == [17, 255, idx, 0, from - 1, to - 1] && from != to
}
fn watch(role: usize, live: bool) {
    let mut status = String::new();
    loop {
        let result = (|| -> Result<()> {
            let d = Device::open(role)?;
            println!(
                "Ready - {} on {} (feature {})",
                NAMES[role], HOME[role], d.index
            );
            status.clear();
            loop {
                let mut buf = [0; 64];
                let n = d.hid.read_timeout(&mut buf, 3000)?;
                if n == 0 {
                    continue;
                }
                if n >= 6 && buf[0] == 17 && buf[2] == d.index && buf[3] == 0 {
                    println!("{} host event (raw) {:02x?}", NAMES[role], &buf[..6]);
                }
                if matches_switch(&buf[..n], d.index, HOME[role], AWAY[role]) {
                    let other = 1 - role;
                    println!(
                        "{} selected {}. Follow target {} channel {}",
                        NAMES[role], AWAY[role], NAMES[other], AWAY[other]
                    );
                    if live {
                        Device::open(other)?.send()?;
                    }
                    return Ok(());
                }
            }
        })();
        if let Err(e) = result {
            if status != e.to_string() {
                status = e.to_string();
                println!("{} - {}", NAMES[role], status)
            }
        }
        thread::sleep(Duration::from_secs(3))
    }
}
fn main() -> Result<()> {
    let mode = std::env::args().nth(1).unwrap_or("observe".into());
    match mode.as_str() {
        "check" => {
            for i in 0..2 {
                let d = Device::open(i)?;
                println!("{} on {} (feature {})", NAMES[i], HOME[i], d.index)
            }
        }
        "observe" | "sync" => {
            let live = mode == "sync";
            println!("Tandem / {mode} / Ctrl+C to stop");
            thread::spawn(move || watch(0, live));
            watch(1, live)
        }
        "both" => {
            let k = Device::open(0)?;
            let m = Device::open(1)?;
            m.send()?;
            k.send()?
        }
        _ => return Err("Use check, observe, sync or both".into()),
    }
    Ok(())
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn channels() {
        for (from, to) in [(PC, MAC), (MAC, PC)] {
            for role in 0..2 {
                assert!(matches_switch(
                    &packet(10, 0, from[role] - 1, to[role] - 1),
                    10,
                    from[role],
                    to[role]
                ));
            }
        }
    }
    #[test]
    fn ignore_unrelated() {
        for p in [
            packet(9, 0, 1, 0),
            packet(10, 10, 1, 0),
            packet(10, 0, 1, 2),
            packet(10, 0, 0, 1),
            packet(10, 0, 1, 1),
        ] {
            assert!(!matches_switch(&p, 10, 2, 1))
        }
        assert!(!matches_switch(&[], 10, 2, 1))
    }
}
