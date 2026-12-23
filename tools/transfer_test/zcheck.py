"""zcheck.py LOCAL DEVPATH - fetch DEVPATH from the board over TFTP and compare with LOCAL."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tftp_bench as tb
local, dev = sys.argv[1], sys.argv[2]
want = open(local, "rb").read()
st, got = tb.retry_busy(tb.get, "192.168.1.199", dev, 1.0)
print("TFTP check %s: %d bytes, %s" % (dev, len(got), "MATCH" if got == want else "MISMATCH (want %d bytes)" % len(want)))
