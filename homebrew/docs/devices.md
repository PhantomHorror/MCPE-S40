# Device compatibility

Shared-launcher apps include profiles for the phones below. A profile chooses
the discovery rules; the running firmware must still pass validation before
native code starts. Similar model names do not imply compatibility.

| Phone | Shared native launcher | Optional PCM audio |
| --- | --- | --- |
| Nokia 6300 / RM-217 | 07.21, 07.30; provisional | 07.21, 07.30; provisional |
| Nokia 6303 classic / RM-443 | 08.90, 10.12 | 08.90 (provisional), 10.12 |
| Nokia C3-00 / RM-614 | 04.60, 08.63 | 04.60, 08.63; provisional |
| Asha 302 / RM-813 | 14.53, 15.09; provisional | 14.53, 15.09; provisional |
| Nokia 301 / RM-839 | No shared launcher | 02.33, 09.04; standalone bindings, provisional |

Provisional features have matching firmware layouts but still need handset
validation. Discovery checks the running firmware rather than selecting from
a version allowlist; other versions can work when their layouts and service
relationships match. Standalone audio support requires a port to supply its own
bootstrap, native services and message pump.

All shared-launcher profiles provide ordinary graphics. The optional accelerated
RGB565 display and keep-awake request support RM-443 08.90 and 10.12; other
profiles use ordinary output. The 6300 and 6303 screens are 240×320 with a numeric
keypad; C3-00 and Asha 302 are 320×240 with a QWERTY keyboard. Apps choose bindings
using the reported input layout.

The Asha 302 uses executable kernel pages for native images and a Java scan for
initial firmware discovery. Its first **Check firmware** can take longer than
on phones with the native scanner. Native applications do not require RAM Booster.

