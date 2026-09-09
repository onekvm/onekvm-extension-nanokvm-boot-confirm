# onekvm-extension-nanokvm-boot-confirm

Second-factor plugin: press the NanoKVM BOOT button to confirm Web login.

The confirm method shows a screen alert through `org.onekvm.Screen.ShowAlert`,
waits for BOOT (`3020000.gpio` line 30) or `cancel_path`, then calls
`Dismiss`. OLED or a touchscreen can display it. The plugin never writes
`/dev/onekvm-oled`.
