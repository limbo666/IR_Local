#!/usr/bin/env python3
"""
IR_Local Remote Overwatch & Stability Auditor
Polls /api/status and /api/diag cleanly without overloading the ESP32.

Usage:
  python tools/overwatch.py                          # defaults to http://ir.local, every 30s
  python tools/overwatch.py http://192.168.128.157 15  # custom URL and interval (seconds)
"""
import csv
import datetime as dt
import json
import os
import sys
import time
import urllib.request

BASE = sys.argv[1].rstrip("/") if len(sys.argv) > 1 else "http://ir.local"
INTERVAL = max(5, int(sys.argv[2])) if len(sys.argv) > 2 else 30
CSV_PATH = "overwatch_log.csv"


def get_json(path, timeout=5):
    t0 = time.perf_counter()
    with urllib.request.urlopen(BASE + path, timeout=timeout) as r:
        data = json.loads(r.read().decode())
    return data, (time.perf_counter() - t0) * 1000.0


def main():
    write_header = not os.path.exists(CSV_PATH)
    last_log = ""
    last_uptime = -1
    print(f"Overwatching {BASE} every {INTERVAL}s  (logging to {CSV_PATH}, Ctrl+C to stop)")
    print(f"{'TIME':<10} {'UP_S':>7} {'RSSI':>5} {'CH':>2} {'HEAP_K':>7} {'MIN_K':>6} {'SEND':>6} {'DISC':>5} {'RTT_MS':>7} {'RST':<9} STATUS")
    print("-" * 92)

    with open(CSV_PATH, "a", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        if write_header:
            w.writerow([
                "timestamp", "ok", "uptime_s", "rssi", "channel", "bssid",
                "free_heap", "min_free_heap", "last_send_ms", "max_send_ms",
                "wifi_disc_count", "last_disc_reason", "last_disc_name",
                "reset_reason", "rtt_ms", "error"
            ])
        while True:
            ts = dt.datetime.now().strftime("%H:%M:%S")
            iso = dt.datetime.now().isoformat(timespec="seconds")
            try:
                st, rtt = get_json("/api/status")
                flags = []
                if last_uptime >= 0 and st.get("uptime_s", 0) < last_uptime:
                    flags.append("REBOOTED!")
                last_uptime = st.get("uptime_s", 0)
                if st.get("rssi", 0) < -75:
                    flags.append("WEAK_WIFI")
                if st.get("free_heap_bytes", 999999) < 80000:
                    flags.append("LOW_HEAP")
                print(
                    f"{ts:<10} {st.get('uptime_s',0):>7} {st.get('rssi',0):>5} "
                    f"{st.get('channel',0):>2} {st.get('free_heap_bytes',0)//1024:>6}K "
                    f"{st.get('min_free_heap_bytes',0)//1024:>5}K {st.get('max_send_ms',0):>5}ms "
                    f"{st.get('wifi_disc_count',0):>5} {rtt:>6.0f}ms "
                    f"{str(st.get('reset_reason','')):<9} {' '.join(flags) or 'OK'}"
                )
                w.writerow([
                    iso, 1, st.get("uptime_s"), st.get("rssi"), st.get("channel"), st.get("bssid"),
                    st.get("free_heap_bytes"), st.get("min_free_heap_bytes"),
                    st.get("last_send_ms"), st.get("max_send_ms"),
                    st.get("wifi_disc_count"), st.get("last_disc_reason"), st.get("last_disc_name"),
                    st.get("reset_reason"), f"{rtt:.1f}", ""
                ])
                f.flush()

                # Print any new lines in persistent /diag.log
                diag, _ = get_json("/api/diag")
                log_text = diag.get("log", "")
                if log_text != last_log:
                    new_part = log_text[len(last_log):] if log_text.startswith(last_log) else log_text
                    for line in new_part.strip().splitlines():
                        print(f"   [DIAG] {line}")
                    last_log = log_text
            except Exception as e:
                print(f"{ts:<10} {'-':>7} {'-':>5} {'-':>2} {'-':>7} {'-':>6} {'-':>6} {'-':>5} {'-':>7} {'-':<9} FAIL: {e}")
                w.writerow([iso, 0, "", "", "", "", "", "", "", "", "", "", "", "", "", str(e)])
                f.flush()
            time.sleep(INTERVAL)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nStopped.")
