#![windows_subsystem = "windows"]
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
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering::SeqCst};
static MAP: AtomicU32 = AtomicU32::new(u32::from_le_bytes([PC[0], PC[1], MAC[0], MAC[1]]));
static PAUSED: AtomicBool = AtomicBool::new(false);
static BUSY: AtomicBool = AtomicBool::new(false);
static STATE: [AtomicU32; 2] = [AtomicU32::new(0), AtomicU32::new(0)];
static ERROR: AtomicBool = AtomicBool::new(false);
fn valid(v: [u8; 4]) -> bool {
    v.iter().all(|n| (1..=3).contains(n)) && v[0] != v[2] && v[1] != v[3]
}
fn mapping() -> [u8; 4] {
    MAP.load(SeqCst).to_le_bytes()
}
#[no_mangle]
pub extern "C" fn configure(raw: u32, paused: i32) -> u32 {
    if valid(raw.to_le_bytes()) {
        MAP.store(raw, SeqCst);
    }
    PAUSED.store(paused != 0, SeqCst);
    MAP.load(SeqCst)
}
#[no_mangle]
pub extern "C" fn snapshot(i: usize) -> u32 {
    match i {
        0 | 1 => STATE[i].load(SeqCst),
        2 => BUSY.load(SeqCst) as u32,
        _ => ERROR.load(SeqCst) as u32,
    }
}
#[no_mangle]
pub extern "C" fn begin_sync() {
    for i in 0..2 {
        thread::spawn(move || watch(i));
    }
}
#[no_mangle]
pub extern "C" fn manual() {
    if BUSY.swap(true, SeqCst) {
        return;
    }
    thread::spawn(|| {
        let result = (|| -> Result<()> {
            let k = Device::open(0)?;
            let m = Device::open(1)?;
            m.send()?;
            k.send()
        })();
        ERROR.store(result.is_err(), SeqCst);
        BUSY.store(false, SeqCst);
    });
}
extern "C" {
    fn tray_main(show: i32) -> i32;
}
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
        if r[4] != 3 || r[5] != mapping()[self.role] - 1 {
            return Err("unexpected current channel".into());
        }
        Ok(())
    }
    fn send(&self) -> Result<()> {
        self.verify()?;
        if self
            .hid
            .write(&packet(self.index, 0x1a, mapping()[2 + self.role] - 1, 0))?
            != 20
        {
            return Err("short switch write".into());
        }
        println!(
            "Requested {} channel {}",
            NAMES[self.role],
            mapping()[2 + self.role]
        );
        Ok(())
    }
}
fn matches_switch(r: &[u8], idx: u8, from: u8, to: u8) -> bool {
    r.len() >= 6 && r[..6] == [17, 255, idx, 0, from - 1, to - 1] && from != to
}
// State 0 means away, 1 means checking, 2 means a channel mismatch,
// 3 means connected without a battery reading. Values 10..110 encode 0..100%.
fn battery(d: &Device) -> Result<u8> {
    let mut idx = query(&d.hid, packet(0, 11, 16, 4))?[4];
    let mut op = 27;
    if idx == 0 {
        idx = query(&d.hid, packet(0, 11, 16, 0))?[4];
        op = 11;
    }
    if idx == 0 {
        return Err("No battery service".into());
    }
    let pct = query(&d.hid, packet(idx, op, 0, 0))?[4];
    if pct <= 100 {
        STATE[d.role].store(10 + pct as u32, SeqCst);
    }
    Ok(idx)
}
fn watch(role: usize) {
    let state = &STATE[role];
    loop {
        let map = mapping();
        let result = (|| -> Result<()> {
            let d = Device::open(role)?;
            state.store(1, SeqCst);
            let batt = battery(&d).unwrap_or(0);
            if state.load(SeqCst) == 1 {
                state.store(3, SeqCst);
            }
            if STATE[1 - role].load(SeqCst) >= 3 {
                ERROR.store(false, SeqCst);
            }
            while map == mapping() {
                let mut buf = [0; 64];
                let n = d.hid.read_timeout(&mut buf, 2000)?;
                if n == 0 {
                    continue;
                }
                if n >= 6 && batt != 0 && buf[..4] == [17, 255, batt, 0] && buf[4] <= 100 {
                    state.store(10 + buf[4] as u32, SeqCst);
                }
                if matches_switch(&buf[..n], d.index, map[role], map[2 + role]) {
                    if !PAUSED.load(SeqCst) && map == mapping() && !BUSY.swap(true, SeqCst) {
                        let sent = Device::open(1 - role).and_then(|other| other.send());
                        ERROR.store(sent.is_err(), SeqCst);
                        BUSY.store(false, SeqCst);
                    }
                    break;
                }
            }
            Ok(())
        })();
        state.store(
            if result
                .as_ref()
                .is_err_and(|e| e.to_string() == "unexpected current channel")
            {
                2
            } else {
                0
            },
            SeqCst,
        );
        if map == mapping() {
            thread::sleep(Duration::from_millis(2000));
        }
    }
}
fn main() {
    let show = match std::env::args().nth(1).as_deref() {
        Some("--show") => 1,
        Some("--quit") => 2,
        Some("--settings") => 3,
        _ => 0,
    };
    std::process::exit(unsafe { tray_main(show) });
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn map_validation() {
        assert!(valid([2, 1, 1, 3]));
        assert!(valid([1, 1, 2, 2]));
        for m in [[0, 1, 2, 2], [2, 2, 2, 1], [1, 1, 3, 1], [4, 1, 2, 2]] {
            assert!(!valid(m))
        }
    }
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
