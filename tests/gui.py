"""Run with a desktop or Xvfb. Uses the real launcher without touching user data."""
import os
from pathlib import Path
import sys
import tempfile
import tkinter as tk
from tkinter import ttk
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import builder
import external


def descendants(parent):
    for widget in parent.winfo_children():
        yield widget
        yield from descendants(widget)


def check_layout(win):
    win.update()
    buttons = {}
    for widget in descendants(win):
        if isinstance(widget, ttk.Button):
            buttons[widget["text"]] = widget
        elif not isinstance(widget, ttk.Label):
            continue
        name = widget["text"]
        assert widget.winfo_ismapped(), name
        x = widget.winfo_rootx() - win.winfo_rootx()
        y = widget.winfo_rooty() - win.winfo_rooty()
        assert 0 <= x <= win.winfo_width() - widget.winfo_width(), name
        assert 0 <= y <= win.winfo_height() - widget.winfo_height(), name
        assert widget.winfo_width() >= widget.winfo_reqwidth(), name
        assert widget.winfo_height() >= widget.winfo_reqheight(), name
    assert {"Play", "Build Game", "Choose tool", "ISO / RVZ", "Log locations"} <= buttons.keys()
    return buttons


def exercise(win):
    try:
        buttons = check_layout(win)
        assert buttons["Play"].instate(["disabled"])
        assert any(isinstance(w, ttk.Entry) and w.get() == external.UPSTREAM for w in descendants(win))
        browser.assert_not_called()
        buttons["Open official release"].invoke()
        if builder.WINDOWS:
            browser.assert_called_once_with(external.UPSTREAM)
        else:
            assert browser.call_args.args[0] == ["/usr/bin/xdg-open", external.UPSTREAM]
        discover.return_value = Path(external.ASSET)
        buttons["Detect again"].invoke()
        check_layout(win)
        discover.side_effect = ValueError(
            f"Incompatible or changed tool. Select the official {external.ASSET} v{external.VERSION}. "
            "On Linux remove group and public write permission.")
        buttons["Detect again"].invoke()
        check_layout(win)
        print("Launcher controls visible for missing, verified and incompatible tools")
    finally:
        win.destroy()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        local = Path(tmp)
        with (patch.multiple(builder, LOCAL=local, OUT=local / "build", DISC=local / "build/game"),
              patch.object(tk.Tk, "mainloop", exercise),
              patch.object(external, "discover", return_value=None) as discover,
              patch("os.startfile" if os.name == "nt" else "subprocess.Popen") as browser):
            builder.gui()
            assert discover.call_count == 3
