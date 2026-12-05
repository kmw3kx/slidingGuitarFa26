# Offline phone preview

Generate a standalone HTML file from the real embedded page:

```sh
python tools/phone-preview/make_preview.py --output /path/to/phone-preview.html
```

Open the resulting file in a browser; no server, board or network is required.
The amber introduction includes a guided two-note exercise and the pending
physical acceptance checks for 1.0.7. Share the HTML file as an attachment.

The simulator replaces every fetch request, never falls back to real networking,
and hides firmware-update settings. Positions and motion are illustrative.
Demo notes are stored in this browser when local storage is available; they
are not the board's saved notes. The production HTML and firmware are unchanged.
