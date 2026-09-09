# onekvm-extension-nanokvm-boot-confirm

Second-factor plugin: press the NanoKVM BOOT button to confirm Web login.

The confirm method shows an OLED alert through `org.onekvm.Core1.Oled.ShowAlert`,
waits for BOOT (`3020000.gpio` line 30) or `cancel_path`, then calls
`DismissAlert`. It never writes `/dev/onekvm-oled`.
