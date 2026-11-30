from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont

out = Path(sys.argv[1])
(out / "assets").mkdir(parents=True, exist_ok=True)
(out / "sce_sys").mkdir(parents=True, exist_ok=True)


def font(size, bold=False):
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    return ImageFont.truetype(name, size)


sources = [
    ("USB Video", "Play an MP4 from USB"),
    ("Network Video", "orbis-url.txt"),
    ("CNO Beta", "New interface"),
    ("Fli", "fli.cx"),
    ("Direct Video", "Browser player"),
    ("CNO Classic", "Fallback interface"),
    ("FMHY", "Video directory"),
]
screens = [
    ("Couldn't open this source", "Circle   Return to sources"),
    ("No readable MP4 found", "The app can see USB. Check that the file ends in .mp4."),
    ("USB drive unavailable", "Reconnect the drive or try the other USB port."),
    ("No network URL found", "Put a direct HTTP(S) MP4 URL in orbis-url.txt on USB."),
    ("Couldn't play this video", "Circle   Return to sources"),
    ("Loading video…", "Circle   Return to sources"),
    ("Paused", "Cross   Resume        Circle   Return to sources"),
    ("Player could not start", "A1   AvPlayer initialization failed. Circle   Back"),
    ("Player could not open the video", "A2   The source could not be opened. Circle   Back"),
    ("Decoder returned no video frame", "A3   Circle   Back"),
    ("Unexpected decoded frame layout", "A4   Circle   Back"),
    ("Display could not present video", "A5   Circle   Back"),
    ("Source never became ready", "A6   Circle   Back"),
    ("Player could not start the tracks", "A7   Circle   Back"),
    ("Software playback failed", "S1   Circle   Back"),
]

with (out / "assets/menu.rgba").open("wb") as raw:
    for selected in range(len(sources) + len(screens)):
        image = Image.new("RGBA", (1280, 720), "#10131e")
        draw = ImageDraw.Draw(image)
        if selected < len(sources):
            draw.rounded_rectangle((78, 64, 134, 120), radius=12, fill="#80e9d7")
            draw.polygon([(101, 78), (101, 106), (123, 92)], fill="#10242a")
            draw.text((78, 136), "Orbis Cinema", font=font(66, True), fill="#f2f4fa")
            draw.text((81, 225), "Choose a source", font=font(27), fill="#afb9cf")
            for index, (name, label) in enumerate(sources):
                x = 80 + index % 4 * 282
                y = 288 + index // 4 * 145
                focused = index == selected
                draw.rounded_rectangle((x, y, x + 268, y + 130), radius=19,
                                       fill="#1b2e37" if focused else "#1a2030",
                                       outline="#80e9d7" if focused else "#343e53",
                                       width=4 if focused else 2)
                draw.text((x + 18, y + 27), name, font=font(26, True), fill="#f2f4fa")
                draw.text((x + 18, y + 75), label, font=font(18), fill="#bec9dc")
            draw.text((80, 622), "D-pad   Choose        Cross   Open        Triangle   Play test clip        Circle   Back",
                      font=font(21), fill="#afb9cf")
        else:
            title, detail = screens[selected - len(sources)]
            draw.text((640, 304), title, font=font(44, True), fill="#f2f4fa", anchor="mm")
            draw.text((640, 386), detail, font=font(25), fill="#afb9cf", anchor="mm")
            if selected - len(sources) in (1, 2):
                draw.text((640, 451), "Triangle   Play test clip        Circle   Return to sources",
                          font=font(21), fill="#afb9cf", anchor="mm")
            elif selected - len(sources) == 3:
                draw.text((640, 451), "Circle   Return to sources",
                          font=font(21), fill="#afb9cf", anchor="mm")
        raw.write(image.tobytes())
        if selected == 0:
            image.convert("RGB").save(out.parent / "preview.png")

icon = Image.new("RGB", (512, 512), "#10131e")
draw = ImageDraw.Draw(icon)
draw.rounded_rectangle((72, 74, 440, 357), radius=42, fill="#80e9d7")
draw.polygon([(213, 147), (213, 287), (322, 217)], fill="#10242a")
draw.text((256, 421), "Orbis Cinema", font=font(41, True), fill="#f2f4fa", anchor="mm")
icon.save(out / "sce_sys/icon0.png")
