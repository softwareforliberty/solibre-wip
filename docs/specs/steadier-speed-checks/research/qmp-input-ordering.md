# Is a QMP input-send-event readable on the guest's evdev device before the flow's next serial-shell command?

Checked: 2026-12-30, against QEMU 11.2.0 (Homebrew `qemu 11.2.0`, source at
tag v11.2.0) and Linux 7.3.3 (`vendor/kernel/org.kernel.linux/get.sh`
VERSION=7.3.3, source at the stable tag v7.3.3). The project's own flow is
read at the checkout's HEAD (a461e987).

## Answer

No. Nothing in QEMU or Linux makes it so. When `input-send-event` returns, QEMU
has given the events to its device model at once. It may also have raised the
guest interrupt, but only when the guest had a read waiting and, for the USB
tablet, that read's polling interval had come round. It may instead still hold
the report for a later kick or a later guest read. In the guest, the event
reaches the evdev buffer, and wakes display-core's libinput, only once the
guest's interrupt and bottom-half work has run on one of its two vCPUs. Nothing
orders that before a serial line sent later.

So R19's "reads every input event waiting" covers the flow's input only if
something first shows that the input reached display-core. The sources give no
signal for that. QMP's return is not one, and neither is the end of the next
serial command. Picking the barrier is a design choice, not a fact. For
example, the flow could wait for the input's own effect in a guest record, or
for a marker the core reports. `smoke::input_done` gives no ordering today: it
only stores `${SECONDS}` (display-screendumps.sh:595-597).

## Findings

The project's setup:

- The machine is `-machine q35 -cpu max -smp 2`, with no `-accel`, so it runs
  under TCG on the Mac. It has `-device qemu-xhci -device usb-tablet`, and with
  a screen it has `virtio-gpu-pci,id=gpu0`. The flow has no virtio-input and no
  USB keyboard. [1]
- So keys go to the PS/2 keyboard that q35's i8042 provides. The `rel` events
  go to the PS/2 mouse, and `abs` and `btn` go to the USB tablet. qmp-session.sh
  says the same in its header. [2] The kernel config enables xHCI, USB HID,
  HID generic and evdev, on top of x86_64_defconfig. [3]

How the flow sends input and reads the reply:

- `qmp::send` runs `input-send-event` through `qmp::execute`, which waits only
  for QMP's `{"return"` line. [2]
- `smoke::click_at` sends the move, sleeps `MOVE_SETTLE` (0.3 s), then sends
  the press, sleeps `FRAME_CLICK_HOLD` (0.1 s), then sends the release. These
  are fixed sleeps, not acknowledgements. [4]
- `step_line` writes the line to the serial FIFO and waits for its output. [5]

What QEMU does before `input-send-event` returns:

- `qmp_input_send_event` calls `qemu_input_event_send` for each event, then
  `qemu_input_event_sync`. With no replay, these call
  `qemu_input_event_send_impl` and `qemu_input_event_sync_impl` directly. Those
  run the handler's `event` and `sync` callbacks at once. QEMU's input queue
  and timer serve only the `send-key` delay path. [6][7]
- **USB tablet:** `hid_pointer_event` updates a queue slot. `hid_pointer_sync`
  commits the slot, then calls `hs->event(hs)`. When the queue is full, it
  merges into the last slot without notifying the guest. [8]
- **USB tablet, continued:** that callback, `usb_hid_changed`, calls
  `usb_wakeup(us->intr, 0)`. `usb_hid_handle_data` returns NAK when no event is
  queued, so the report goes out only when the guest's interrupt-IN transfer is
  retried. [9] `usb_wakeup` reaches the bus's `wakeup_endpoint` by a direct
  call. [10]
- **xHCI:** `xhci_wakeup_endpoint` calls `xhci_kick_ep` directly. [11] A
  transfer that NAKed stays pending in `epctx->retry` and is retried on the
  next kick. [11]
- **xHCI, continued:** for an interrupt endpoint, `xhci_submit` computes
  `mfindex_kick = MAX(ROUND_UP(mfindex, interval), mfindex_last + interval)`.
  If that time is still ahead, it arms `kick_timer` and returns without sending
  the packet. So the report can wait for the next polling interval on the
  virtual clock, after QMP has returned. [11]
- **xHCI, completion:** `xhci_event` writes the event TRB, then calls
  `xhci_intr_raise` with no moderation, because IMOD is stored but never used.
  `xhci_intr_raise` returns early while an earlier interrupt is still pending,
  that is, while the guest has not yet cleared ERDP_EHB. [11]
- **USB tablet, guest side:** the guest's `hid_irq_in` sends a new interrupt-IN
  URB only after it has handled the last report. Until then QEMU has no
  transfer to complete, and the report waits in its HID queue. [13]
- **PS/2 keyboard:** `ps2_queue` appends a byte and calls `ps2_raise_irq`
  (`qemu_set_irq`) at once. `ps2_read_data` lowers the line and raises it again
  while bytes remain, so a press and release reach the guest one byte per guest
  read. [14]
- **PS/2 keyboard, continued:** in the i8042, `kbd-throttle` defaults to false.
  `kbd_safe_update_irq` holds back the IRQ while the previous byte is unread
  (`KBD_STAT_OBF`). So only the first byte's IRQ is sure to be raised when QMP
  returns. [15]

What the guest does after the interrupt:

- xHCI's `hc_driver` flags include `HCD_BH`. `usb_hcd_giveback_urb` then hands
  interrupt URBs to `system_bh_highpri_wq` instead of completing them in the
  hard interrupt. So the HID report reaches the input layer from a BH work
  item, later than the interrupt. [12][16]
- `hid_irq_in` handles the report in the URB completion, then sends the URB
  again. [13]
- evdev stores events in each client's buffer, but a reader sees them only up
  to the last `SYN_REPORT`. It wakes readers with `wake_up_interruptible_poll`
  only when a non-empty `SYN_REPORT` arrives. [17]
- display-core reads input through `libinput_dispatch` (display-core/devices/
  input.cc:188), so an event that is not yet in the evdev buffer is not "an
  input event waiting for it" when the settle is handled. [18]

Why the serial command is not ordered after the input:

- The serial line goes another way: through the chardev into QEMU's UART, then
  the guest's tty layer, the shell, `kill`, and the signal to display-core. The
  guest has two vCPUs (`-smp 2`). None of the sources above orders the USB BH
  or i8042 work before the tty work or the signal. The host sends the events in
  order, but the guest may take them in either order. [1][12][16]

## Sources

1. run-boot-qemu.sh, `scripts/during-make/run-boot-qemu.sh` lines 155-231
   (`console_args`, `boot`), read 2026-12-30.
2. qmp-session.sh, `scripts/on-audit/boot-smoke/qmp-session.sh` (header,
   `qmp::execute`, `qmp::send`, `qmp::key`, `qmp::button`), read 2026-12-30.
3. Kernel config fragment, `config/kernel.config`, and its merge onto
   x86_64_defconfig + kvm_guest.config in `Makefile` line 2195, read
   2026-12-30.
4. window-steps.sh, `scripts/on-audit/boot-smoke/window-steps.sh` lines 61 and
   195-213, and display-screendumps.sh line 53 (`FRAME_CLICK_HOLD`), read
   2026-12-30.
5. boot-smoke-test-qemu.sh, `scripts/on-audit/boot-smoke-test-qemu.sh` lines
   554-559 (`step_line`), and display-screendumps.sh lines 595-612
   (`smoke::input_done`, `smoke::await_caret`), read 2026-12-30.
6. QEMU v11.2.0 `ui/input.c` (`qmp_input_send_event`,
   `qemu_input_event_send[_impl]`, `qemu_input_event_sync[_impl]`),
   https://raw.githubusercontent.com/qemu/qemu/v11.2.0/ui/input.c, read
   2026-12-30.
7. QEMU v11.2.0 `replay/replay-input.c`,
   https://raw.githubusercontent.com/qemu/qemu/v11.2.0/replay/replay-input.c,
   read 2026-12-30.
8. QEMU v11.2.0 `hw/input/hid.c` (`hid_pointer_event`, `hid_pointer_sync`,
   `hid_pointer_poll`),
   https://raw.githubusercontent.com/qemu/qemu/v11.2.0/hw/input/hid.c, read
   2026-12-30.
9. QEMU v11.2.0 `hw/usb/dev-hid.c` (`usb_hid_changed`,
   `usb_hid_handle_data`),
   https://raw.githubusercontent.com/qemu/qemu/v11.2.0/hw/usb/dev-hid.c, read
   2026-12-30.
10. QEMU v11.2.0 `hw/usb/core.c` (`usb_wakeup`),
    https://raw.githubusercontent.com/qemu/qemu/v11.2.0/hw/usb/core.c, read
    2026-12-30.
11. QEMU v11.2.0 `hw/usb/hcd-xhci.c` (`xhci_wakeup_endpoint`,
    `xhci_kick_epctx`, `xhci_submit`, `xhci_calc_intr_kick`,
    `xhci_check_intr_iso_kick`, `xhci_try_complete_packet`, `xhci_event`,
    `xhci_intr_raise`),
    https://raw.githubusercontent.com/qemu/qemu/v11.2.0/hw/usb/hcd-xhci.c, read
    2026-12-30.
12. Linux v7.3.3 `drivers/usb/core/hcd.c` (`usb_hcd_giveback_urb`),
    https://raw.githubusercontent.com/gregkh/linux/v7.3.3/drivers/usb/core/hcd.c,
    read 2026-12-30.
13. Linux v7.3.3 `drivers/hid/usbhid/hid-core.c` (`hid_irq_in`),
    https://raw.githubusercontent.com/gregkh/linux/v7.3.3/drivers/hid/usbhid/hid-core.c,
    read 2026-12-30.
14. QEMU v11.2.0 `hw/input/ps2.c` (`ps2_queue`, `ps2_raise_irq`,
    `ps2_read_data`),
    https://raw.githubusercontent.com/qemu/qemu/v11.2.0/hw/input/ps2.c, read
    2026-12-30.
15. QEMU v11.2.0 `hw/input/pckbd.c` (`kbd_safe_update_irq`, `kbd-throttle`
    property), https://raw.githubusercontent.com/qemu/qemu/v11.2.0/hw/input/pckbd.c,
    read 2026-12-30.
16. Linux v7.3.3 `drivers/usb/host/xhci.c` (`xhci_hc_driver.flags`),
    https://raw.githubusercontent.com/gregkh/linux/v7.3.3/drivers/usb/host/xhci.c,
    read 2026-12-30.
17. Linux v7.3.3 `drivers/input/evdev.c` (`evdev_pass_values`,
    `__pass_event`, `evdev_read`, `evdev_poll`),
    https://raw.githubusercontent.com/gregkh/linux/v7.3.3/drivers/input/evdev.c,
    read 2026-12-30.
18. display-core's input device,
    `src/services/org.solibre.display/display-core/devices/input.cc` line 188,
    read 2026-12-30.

## Not settled

- The sources don't name a barrier. They show that QMP's return orders nothing
  in the guest. Which barrier the flow should use is a design choice. One
  option is an effect of the input seen in a guest record, such as
  `core/windows`. Another is a marker or count that display-core reports. A
  fixed sleep is a third, though R13 already rules sleeps out for the settle
  itself.
- The kernel sources were read from the gregkh/linux GitHub mirror at tag
  v7.3.3, because git.kernel.org refused the fetch (403). The vendored tree is
  not unpacked in this checkout. The tablet's endpoint interval, from its
  bInterval and the guest's xHCI endpoint context, was not looked up. It sets
  how long a kick may be held back, not whether it can be.
- These sources were read through a summarizing fetch, which quoted short
  lines. I did not read whole functions line by line.
