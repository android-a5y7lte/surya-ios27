#!/usr/bin/env python3
"""ablate-launchd-cache.py IN OUT KEY : load Apple-binary launchd cache
IN, delete LaunchDaemons/<KEY>, write the result as binary plist to OUT.
KEY is the plist-path suffix, e.g. 'com.apple.mobileactivationd.plist'.

/System/Library/xpc/launchd.plist is a 2.5 MB binary plist whose top-level
'LaunchDaemons' dict holds 732 pre-compiled daemon jobs keyed by on-disk
path, e.g. /System/Library/LaunchDaemons/<KEY>.  Launchd loads this cache
via /usr/libexec/launchd_cache_loader and does not consult the on-disk
LaunchDaemons directory when the cache is present.  To stop a daemon from
starting, drop its entry out of the cache.
"""
import plistlib, sys

if len(sys.argv) != 4:
    sys.exit('usage: ablate-launchd-cache.py IN OUT KEY')

inp, outp, key = sys.argv[1], sys.argv[2], sys.argv[3]

with open(inp, 'rb') as f:
    pl = plistlib.load(f)

ld = pl.get('LaunchDaemons', {})
before = len(ld)
target_path = f'/System/Library/LaunchDaemons/{key}'
if target_path not in ld:
    sys.exit(f'key not found: {target_path}')
del ld[target_path]
after = len(ld)
print(f'LaunchDaemons: {before} -> {after} entries (removed {target_path})')

with open(outp, 'wb') as f:
    plistlib.dump(pl, f, fmt=plistlib.FMT_BINARY)

print(f'wrote {outp}')
