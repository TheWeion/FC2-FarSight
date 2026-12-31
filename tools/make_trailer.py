"""media/trailer.mp4 out of game clips, the turns art/promo.py renders and the pictures in media/:
  python3 tools/make_trailer.py <clips folder> <turns folder> <work folder>
SCENES is the whole cut, in order. Needs ffmpeg, Inkscape and numpy, and Fira Sans."""
import os
import subprocess
import sys
import wave
from concurrent.futures import ThreadPoolExecutor

import numpy

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MEDIA, SOUNDS = os.path.join(ROOT, "media"), os.path.join(ROOT, "assets", "sounds")
WIDE, TALL, FPS, RATE = 1920, 1080, 60, 48000
CREAM = "#d8ccb6"

# clip: file, from, how long it is on screen, its speed, caption, when that comes
# turn: model, its sounds' name, its power-up, name, line beneath
# still: picture, seconds, zoom from and to, where to (of the picture, 0 to 1), caption
SCENES = [
    ("clip", "night.mp4", 1.3, 4.7, 1.0, "SEE IN THE DARK", 2.3),
    ("still", "title.png", 2.8, 1.0, 1.05, (0.5, 0.45), ""),
    ("turn", "pnv57e", "pnv57", "gen1", "PNV-57E", "GENERATION 1, WITH AN INFRARED LAMP"),
    ("turn", "pvs5", "pvs5", "gen2", "AN/PVS-5", "GENERATION 2"),
    ("turn", "pvs7", "pvs7", "gen3", "AN/PVS-7D", "GENERATION 3, ONE TUBE"),
    ("turn", "pvs15", "pvs15", "gen3", "AN/PVS-15", "GENERATION 3, TWO TUBES"),
    ("clip", "thermal.mp4", 0.0, 2.8, 0.5, "SEE THE HEAT", 0.2),
    ("still", "screenshots/5-thermal-face.jpg", 2.2, 1.35, 1.5, (0.49, 0.45), ""),
    ("turn", "thermal160", "x200", "thermal", "X200XP", "THERMAL, 160 X 120"),
    ("turn", "thermal320", "renegade", "thermal", "RENEGADE-320", "THERMAL, 320 X 240"),
    ("turn", "psq20", "psq20", "dual", "AN/PSQ-20", "NIGHT VISION AND THERMAL AT ONCE"),
    ("still", "models/sights.jpg", 2.8, 1.0, 1.08, (0.5, 0.5), "SIGHTS AND SCOPE MODULES"),
    ("still", "screenshots/4-thermal-sight-black-hot.jpg", 3.2, 1.25, 2.6, (0.4995, 0.495), "PUT IT ON YOUR RIFLE"),
    ("still", "trailer-end.png", 3.4, 1.0, 1.04, (0.5, 0.45), ""),
]
TURN = 100 / FPS


def ffmpeg(*arguments):
    subprocess.run(["ffmpeg", "-v", "error", "-y", *map(str, arguments)], check=True)


def lettering(path, body):
    with open(path + ".svg", "w") as file:
        file.write(f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {WIDE} {TALL}" width="{WIDE}" height="{TALL}"><defs>
<filter id="rough" x="-10%" y="-10%" width="120%" height="120%"><feTurbulence type="fractalNoise" baseFrequency="0.012 0.05" numOctaves="4" seed="7" result="n"/><feDisplacementMap in="SourceGraphic" in2="n" scale="30" xChannelSelector="R" yChannelSelector="G"/></filter>
<filter id="wear" x="-5%" y="-5%" width="110%" height="110%"><feTurbulence type="fractalNoise" baseFrequency="0.05" numOctaves="4" seed="3"/><feColorMatrix values="0 0 0 0 0  0 0 0 0 0  0 0 0 0 0  0 0 0 -9 7"  result="m"/><feComposite in="SourceGraphic" in2="m" operator="in"/></filter></defs>
<g font-family="Fira Sans Condensed" font-weight="900" fill="{CREAM}">{body}</g></svg>''')
    subprocess.run(["inkscape", path + ".svg", "-o", path], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def strip(text):
    return (f'<rect x="-60" y="70" width="{150 + 43 * len(text)}" height="118" fill="#6e2c17" opacity=".92" filter="url(#rough)"/>'
            f'<text x="70" y="157" font-size="80" filter="url(#wear)">{text}</text>')


def plate(name, line):
    return (f'<rect x="-60" y="800" width="{150 + 62 * len(name)}" height="140" fill="#6e2c17" opacity=".92" filter="url(#rough)"/>'
            f'<text x="90" y="908" font-size="116" filter="url(#wear)">{name}</text>'
            f'<text x="92" y="998" font-size="42" letter-spacing="5" opacity=".9">{line}</text>')


def seconds(scene):
    return {"clip": lambda: scene[3], "still": lambda: scene[2], "turn": lambda: TURN}[scene[0]]()


def picture(job):
    """One scene without sound, all in the same form, so that they can be put end to end."""
    index, scene, clips, turns, work = job
    out, length = f"{work}/{index:02d}.mp4", seconds(scene)
    letters, at = f"{work}/{index:02d}.png", 0.0
    if scene[0] == "clip":
        _, name, start, _, speed, caption, at = scene
        source = ["-ss", start, "-t", length * speed + 0.1, "-i", f"{clips}/{name}"]
        look = f"crop=ih*16/9:ih,scale={WIDE}:{TALL}:flags=lanczos,setpts=(PTS-STARTPTS)/{speed},fps={FPS}"
    elif scene[0] == "turn":
        caption = scene[4]
        source = ["-framerate", FPS, "-i", f"{turns}/{scene[1]}_%04d.jpg"]
        look = "null"
    else:
        _, name, _, low, high, (x, y), caption = scene
        source, frames = ["-i", f"{MEDIA}/{name}"], round(length * FPS)
        zoom = f"({low}+({high}-{low})*on/{frames})"
        # Drawn large first: zoompan moves by whole pixels, which shows as a shake.
        look = (f"crop='min(iw,ih*16/9)':ih:'(iw-ow)/2':0,scale=7680:4320,zoompan=z='{zoom}':x='(iw-iw/zoom)*{x}':y='(ih-ih/zoom)*{y}':"
                f"d={frames}:s={WIDE}x{TALL}:fps={FPS}")
    graph = f"[0:v]{look},format=yuv420p[v]"
    if caption:
        source += ["-loop", 1, "-framerate", FPS, "-i", letters]
        slide = f"-{WIDE}*pow(max(0,1-(t-{at})/0.22),3)"
        graph += f";[v][1:v]overlay=x='{slide}':y=0:enable='gte(t,{at})',format=yuv420p[v2]"
    ffmpeg(*source, "-filter_complex", graph, "-map", "[v2]" if caption else "[v]", "-t", length, "-r", FPS,
           "-c:v", "libx264", "-preset", "fast", "-crf", 14, "-threads", 2, out)
    return out


def heard(path, start=0.0, length=None, speed=1.0):
    """Any file's sound as numbers, two channels; nothing where it has none."""
    cut = ["-t", str(length)] if length else []
    slow = [] if speed == 1.0 else ["-af", f"asetrate={int(RATE * speed)},aresample={RATE}"]
    run = subprocess.run(["ffmpeg", "-v", "error", "-ss", str(start), *cut, "-i", path, "-vn", *(["-ar", str(RATE)]), *slow, "-ac", "2", "-f", "f32le", "-"],
                         capture_output=True)
    return numpy.frombuffer(run.stdout, "<f4").reshape(-1, 2)


def sound(clips, path):
    total = sum(map(seconds, SCENES))
    mix = numpy.zeros((int((total + 1) * RATE), 2))

    def add(at, what, gain):
        first = int(at * RATE)
        what = what[: len(mix) - first]
        mix[first:first + len(what)] += what * gain

    def hit(at, gain=0.5):
        t = numpy.arange(int(1.6 * RATE)) / RATE
        boom = numpy.sin(2 * numpy.pi * (42 * t + 9 * (1 - numpy.exp(-t * 14)))) * numpy.exp(-t * 3.2)
        add(at, numpy.stack([boom, boom], 1), gain)

    own = lambda name: heard(f"{SOUNDS}/{name}.wav")
    at = 0.0
    for scene in SCENES:
        length = seconds(scene)
        if scene[0] == "clip":
            what = heard(f"{clips}/{scene[1]}", scene[2], length * scene[4], scene[4])
            fade = numpy.minimum(1, numpy.minimum(numpy.arange(len(what)), numpy.arange(len(what))[::-1]) / (0.03 * RATE))
            add(at, what * fade[:, None], 1.0)
        elif scene[0] == "turn":
            add(at, own(f"flipdown_{scene[2]}_1"), 0.8)
            add(at + 0.55, own(f"poweron_{scene[3]}_1"), 0.55)
            hit(at, 0.22)
        else:
            hit(at)
        at += length
    # Under it all a low drone, in from the title on.
    t = numpy.arange(len(mix)) / RATE
    start = seconds(SCENES[0])
    drone = (numpy.sin(2 * numpy.pi * 55 * t) + 0.6 * numpy.sin(2 * numpy.pi * 82.6 * t) + 0.35 * numpy.sin(2 * numpy.pi * 110.3 * t)) * (0.75 + 0.25 * numpy.sin(2 * numpy.pi * 0.23 * t))
    mix += (drone * 0.05 * numpy.clip((t - start) / 0.6, 0, 1))[:, None]
    mix *= numpy.clip((total - t) / 1.5, 0, 1)[:, None]
    mix = numpy.tanh(mix[: int(total * RATE)])
    with wave.open(path, "wb") as file:
        file.setnchannels(2), file.setsampwidth(2), file.setframerate(RATE)
        file.writeframes((mix * 32000).astype("<i2").tobytes())
    return total


def main(clips, turns, work):
    os.makedirs(work, exist_ok=True)
    for index, scene in enumerate(SCENES):  # One at a time: two Inkscapes at once crash.
        text = plate(scene[4], scene[5]) if scene[0] == "turn" else scene[5] and strip(scene[5]) if scene[0] == "clip" else scene[6] and strip(scene[6])
        if text:
            lettering(f"{work}/{index:02d}.png", text)
    with ThreadPoolExecutor(3) as pool:
        parts = list(pool.map(picture, [(i, s, clips, turns, work) for i, s in enumerate(SCENES)]))
    with open(f"{work}/list.txt", "w") as file:
        file.writelines(f"file '{os.path.abspath(p)}'\n" for p in parts)
    total = sound(clips, f"{work}/sound.wav")
    ffmpeg("-f", "concat", "-safe", 0, "-i", f"{work}/list.txt", "-i", f"{work}/sound.wav",
           "-vf", f"fade=in:d=0.4,fade=out:st={total - 0.9}:d=0.9", "-af", "loudnorm=I=-16:TP=-1.5",
           "-c:v", "libx264", "-preset", "slow", "-crf", 18, "-maxrate", "16M", "-bufsize", "32M", "-pix_fmt", "yuv420p",
           "-c:a", "aac", "-b:a", "192k", "-ar", RATE, "-movflags", "+faststart", "-t", total, os.path.join(MEDIA, "trailer.mp4"))
    print(f"{total:.1f} s")


if __name__ == "__main__":
    main(*sys.argv[1:])
