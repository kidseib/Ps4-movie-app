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
    ("CNO Beta", "New interface"),
    ("Fli", "fli.cx"),
    ("Direct Video", "Open a media URL"),
    ("CNO Classic", "Fallback interface"),
    ("FMHY", "Video directory"),
]
with (out / "assets/menu.rgba").open("wb") as raw:
    for selected in range(len(sources) + 1):
        image = Image.new("RGBA", (1280, 720), "#10131e")
        draw = ImageDraw.Draw(image)
        draw.rounded_rectangle((78, 95, 134, 151), radius=12, fill="#80e9d7")
        draw.polygon([(101, 109), (101, 137), (123, 123)], fill="#10242a")
        draw.text((78, 174), "Orbis Cinema", font=font(70, True), fill="#f2f4fa")
        draw.text((81, 268), "Choose a source or open a video", font=font(27), fill="#afb9cf")
        for index, (name, url) in enumerate(sources):
            x = 80 + index * 226
            focused = index == selected
            draw.rounded_rectangle((x, 343, x + 216, 549), radius=22,
                                   fill="#1b2e37" if focused else "#1a2030",
                                   outline="#80e9d7" if focused else "#343e53", width=4 if focused else 2)
            draw.text((x + 14, 389), name, font=font(26, True), fill="#f2f4fa")
            draw.text((x + 14, 465), url, font=font(18), fill="#bec9dc")
        if selected == len(sources):
            draw.rounded_rectangle((301, 245, 979, 509), radius=22, fill="#242d40",
                                   outline="#ffb6a0", width=3)
            draw.text((350, 303), "Couldn't open this source", font=font(31, True), fill="#fff1ea")
            draw.text((350, 389), "Circle   Return to sources", font=font(25), fill="#f2f4fa")
        else:
            draw.text((80, 625), "D-pad   Choose         Cross   Open         Circle   Exit",
                      font=font(24), fill="#afb9cf")
        raw.write(image.tobytes())
        if selected == 0:
            image.convert("RGB").save(out.parent / "preview.png")

icon = Image.new("RGB", (512, 512), "#10131e")
draw = ImageDraw.Draw(icon)
draw.rounded_rectangle((72, 74, 440, 357), radius=42, fill="#80e9d7")
draw.polygon([(213, 147), (213, 287), (322, 217)], fill="#10242a")
draw.text((256, 421), "Orbis Cinema", font=font(41, True), fill="#f2f4fa", anchor="mm")
icon.save(out / "sce_sys/icon0.png")
