---
name: Bug
about: Something logs, decodes or builds wrongly
---

**What happened, and what you expected**

**Versions**: firmware (the `fw=` value in the `# valid=…` line the board prints on the serial console after each shot, or `firmware_version` on the shot in `/api/v1/shots`; no need to reset the board), the commit the server was built from if you know it, and the detector version shown in the shot list

**Machine**: model, and the string the display shows at power-on (ours is `02.4`)

**Evidence**: serial log, shot id, or a capture
