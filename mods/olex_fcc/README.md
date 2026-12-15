# FCC switch (`olex_fcc`)

Turns FCC mode on and off from the menu of DJI Goggles 3 (**More > tinkerglass > Mods > FCC switch > FCC mode**), without a file on the card. In the list the joystick chooses, a press takes the choice and closes it, left or Back closes it without a change. It applies when the drone reconnects.

When the drone links, `dji_glasses` looks for `ham_cfg_support` on the card and in `/factory_data` and sends
1 or 0 to the radio and the drone. The mod answers those lookups: **on** = both are there, **off** = neither is,
**auto** (the default) = the real answer. It never creates, changes or removes the files. DJI's program
remembers a 1 until it restarts, so while FCC is off the mod also turns that 1 into a 0 in the message.

> FCC transmit power exceeds CE limits. Use it only where your local radio rules allow.

```sh
./tg dev build --experimental
./tg dev push olex_fcc --experimental   # RAM only: gone after a reboot
./tg logs --mod=olex_fcc --since=session
```

AGPL-3.0-or-later, see LICENSE and NOTICE.
