#!/usr/bin/env python3
"""Writes the game data of the layer: the shop's items, their names in every language, the pickups, the shop's
pictures and the messages of its computer. The goggles go into layer/, the scope modules and sights into
layer-modules/, which is a package of its own because they are of no use without Aiming Overhaul and Weapon
Customization.

    tools/make_layer.py --game "<Far Cry 2>" --jackall "<command that runs jackall-cli>"

The game is only read. Run it again when a device, a price, a word, a model or a picture in assets/icons changes;
what it writes is committed, so that a release can be packed without the game.
"""
import argparse
import pathlib
import re
import shlex
import shutil
import subprocess
import tempfile
import zlib

from adverts import ADVERTS, NIGHT_SIGHTS as NIGHT_WORDS, PAGES, SIGHTS as SIGHT_WORDS

ROOT = pathlib.Path(__file__).resolve().parent.parent
GOGGLES = ROOT / "layer" / "mods"
MODULES = ROOT / "layer-modules" / "mods"

# By Device in src/devices.h: the model, the cost in diamonds and the act it goes on sale in.
DEVICES = [("pnv57e", 10, 1), ("pvs5", 20, 1), ("pvs7", 35, 1), ("pvs15", 50, 2),
           ("thermal160", 30, 1), ("thermal320", 60, 2), ("psq20", 90, 2)]
# By Module, None left out.
SCOPE_MODULES = [("module_nv", 30, 1), ("module_thermal", 55, 2)]
# And the thermal sights after them, with the holographic one of Weapon Customization's that each takes the place of.
SIGHTS = [("sight_nato", 50, 2, "nato holo sight"), ("sight_soviet", 30, 1, "soviet holo sight")]
# The night vision ones after those, likewise.
NIGHT_SIGHTS = [("sight_pvs17", 40, 1, "nato holo sight"), ("sight_malysh", 20, 1, "soviet holo sight")]
# Free ids in both worlds' libraries: one a device, then one a module, then two a device worn, then the armoury's crate,
# one a device in it, one a sight, the switches, one a module and sight for what moves on it, all of a night vision sight's, and what an M249's cover carries. A save keeps the ids of what was dropped, so a new one goes last.
FIRST_ENTITY_ID = 81420
GUN_LIGHTS = "00000501"
# The parts src/worn.cpp makes on the player's head.
WORN = ["band", "optic"]
CRATE_ID = FIRST_ENTITY_ID + len(DEVICES) + len(SCOPE_MODULES) + len(DEVICES) * len(WORN)
# What changes the picture on a pair that has more than one, and the piece of housing it is on, which its wearer sees.
SWITCHES = [(model, part) for model in ("thermal160", "thermal320", "psq20") for part in ("switch", "mount")]
KNOBS = [(model, part) for model in ("pnv57e", "pvs5", "pvs7", "pvs15") for part in ("switch", "mount")]
# And the brightness's, where that has its own, on the same piece of housing or another.
DIALS = [("thermal160", "dial"), ("thermal160", "rest"), ("thermal320", "dial"), ("psq20", "dial")]
LATER = [("thermal320", "dim"), ("thermal320", "prev"), ("thermal160", "prev")]
# What src/scope_model.cpp makes on the gun, by module.
ON_THE_GUN = ["ScopeModuleNV", "ScopeModuleThermal"]
SIGHTS_ON_THE_GUN = ["ThermalSightNato", "ThermalSightSoviet"]
NIGHT_SIGHTS_ON_THE_GUN = ["NightSightNato", "NightSightSoviet"]

# Per language: the names of night vision goggles, thermal goggles and fused goggles; the shop's line under each
# device and the text on Inventory Overhaul's note; the two modules' names and the line under them.
WORDS = {
    "english": (
        ("{} Night Vision Goggles", "{} Thermal Goggles", "{} Fusion Goggles"),
        (("Generation 1", "Soviet tank driver's goggles. A dim, grainy picture, and an infrared lamp that anyone can see."),
         ("Generation 2", "American goggles from the seventies. Better than starlight, worse than a torch."),
         ("Generation 3", "One tube shown to both eyes. Clear on a moonlit night."),
         ("Generation 3, two tubes", "Two of the best tubes money can buy. Clear on any night."),
         ("Thermal, 160 x 120", "Shows heat, coarsely and slowly. Gives off no light."),
         ("Thermal, 320 x 240", "Shows heat, sharply and smoothly. Gives off no light."),
         ("Night vision and thermal", "Night vision with heat laid over it. The newest there is.")),
        ("Night Vision Scope Module", "Thermal Scope Module"), "Scope Accessory"),
    "french": (
        ("Lunettes de vision nocturne {}", "Lunettes thermiques {}", "Lunettes à fusion {}"),
        (("Génération 1", "Lunettes de conducteur de char soviétique. Image sombre et granuleuse, et une lampe infrarouge visible de tous."),
         ("Génération 2", "Lunettes américaines des années soixante-dix. Mieux que les étoiles, moins bien qu'une lampe."),
         ("Génération 3", "Un seul tube pour les deux yeux. Image nette au clair de lune."),
         ("Génération 3, deux tubes", "Deux des meilleurs tubes qui se vendent. Image nette par toutes les nuits."),
         ("Thermique, 160 x 120", "Montre la chaleur, grossièrement et lentement. N'émet aucune lumière."),
         ("Thermique, 320 x 240", "Montre la chaleur, nettement et sans saccades. N'émet aucune lumière."),
         ("Vision nocturne et thermique", "La vision nocturne avec la chaleur par-dessus. Ce qui se fait de plus récent.")),
        ("Module de vision nocturne pour lunette", "Module thermique pour lunette"), "Accessoire de lunette"),
    "german": (
        ("Nachtsichtbrille {}", "Wärmebildbrille {}", "Fusionsbrille {}"),
        (("Generation 1", "Brille sowjetischer Panzerfahrer. Dunkles, körniges Bild und eine Infrarotlampe, die jeder sieht."),
         ("Generation 2", "Amerikanische Brille aus den Siebzigern. Besser als Sternenlicht, schlechter als eine Taschenlampe."),
         ("Generation 3", "Eine Röhre für beide Augen. Klares Bild bei Mondlicht."),
         ("Generation 3, zwei Röhren", "Zwei der besten Röhren, die es zu kaufen gibt. Klares Bild in jeder Nacht."),
         ("Wärmebild, 160 x 120", "Zeigt Wärme, grob und träge. Gibt kein Licht ab."),
         ("Wärmebild, 320 x 240", "Zeigt Wärme, scharf und flüssig. Gibt kein Licht ab."),
         ("Nachtsicht und Wärmebild", "Nachtsicht mit darübergelegtem Wärmebild. Das Neueste, was es gibt.")),
        ("Nachtsichtmodul für Zielfernrohre", "Wärmebildmodul für Zielfernrohre"), "Zielfernrohrzubehör"),
    "italian": (
        ("Visore notturno {}", "Visore termico {}", "Visore a fusione {}"),
        (("Generazione 1", "Visore da carrista sovietico. Immagine scura e sgranata, e una lampada a infrarossi che vedono tutti."),
         ("Generazione 2", "Visore americano degli anni settanta. Meglio delle stelle, peggio di una torcia."),
         ("Generazione 3", "Un solo tubo per entrambi gli occhi. Nitido al chiaro di luna."),
         ("Generazione 3, due tubi", "Due dei migliori tubi in commercio. Nitido in ogni notte."),
         ("Termico, 160 x 120", "Mostra il calore, in modo grezzo e lento. Non emette luce."),
         ("Termico, 320 x 240", "Mostra il calore, nitido e fluido. Non emette luce."),
         ("Visione notturna e termica", "Visione notturna con il calore sovrapposto. Il più recente che ci sia.")),
        ("Modulo notturno per mirino", "Modulo termico per mirino"), "Accessorio per mirino"),
    "spanish": (
        ("Gafas de visión nocturna {}", "Gafas térmicas {}", "Gafas de fusión {}"),
        (("Generación 1", "Gafas de tanquista soviético. Imagen oscura y granulada, y una lámpara infrarroja que ve cualquiera."),
         ("Generación 2", "Gafas estadounidenses de los setenta. Mejor que las estrellas, peor que una linterna."),
         ("Generación 3", "Un solo tubo para los dos ojos. Imagen clara a la luz de la luna."),
         ("Generación 3, dos tubos", "Dos de los mejores tubos del mercado. Imagen clara en cualquier noche."),
         ("Térmicas, 160 x 120", "Muestran el calor, de forma tosca y lenta. No emiten luz."),
         ("Térmicas, 320 x 240", "Muestran el calor, con nitidez y fluidez. No emiten luz."),
         ("Visión nocturna y térmica", "Visión nocturna con el calor superpuesto. Lo más nuevo que hay.")),
        ("Módulo nocturno para mira", "Módulo térmico para mira"), "Accesorio de mira"),
    "polish": (
        ("Noktowizor {}", "Termowizor {}", "Gogle fuzyjne {}"),
        (("Generacja 1", "Gogle radzieckiego kierowcy czołgu. Ciemny, ziarnisty obraz i lampa podczerwieni, którą widzi każdy."),
         ("Generacja 2", "Amerykańskie gogle z lat siedemdziesiątych. Lepsze niż światło gwiazd, gorsze niż latarka."),
         ("Generacja 3", "Jedna lampa na oboje oczu. Wyraźny obraz przy księżycu."),
         ("Generacja 3, dwie lampy", "Dwie z najlepszych lamp, jakie można kupić. Wyraźny obraz każdej nocy."),
         ("Termowizja, 160 x 120", "Pokazuje ciepło, zgrubnie i powoli. Nie daje światła."),
         ("Termowizja, 320 x 240", "Pokazuje ciepło, ostro i płynnie. Nie daje światła."),
         ("Noktowizja i termowizja", "Noktowizja z nałożonym obrazem ciepła. Najnowsze, co istnieje.")),
        ("Moduł noktowizyjny do lunety", "Moduł termowizyjny do lunety"), "Akcesorium do lunety"),
    "czech": (
        ("Noktovizor {}", "Termovizní brýle {}", "Fúzní brýle {}"),
        (("Generace 1", "Brýle sovětského řidiče tanku. Tmavý, zrnitý obraz a infračervená lampa, kterou vidí každý."),
         ("Generace 2", "Americké brýle ze sedmdesátých let. Lepší než světlo hvězd, horší než baterka."),
         ("Generace 3", "Jeden zesilovač pro obě oči. Jasný obraz za měsíční noci."),
         ("Generace 3, dva zesilovače", "Dva z nejlepších zesilovačů, jaké lze koupit. Jasný obraz za každé noci."),
         ("Termovize, 160 x 120", "Ukazuje teplo, hrubě a pomalu. Nevydává žádné světlo."),
         ("Termovize, 320 x 240", "Ukazuje teplo, ostře a plynule. Nevydává žádné světlo."),
         ("Noční vidění a termovize", "Noční vidění s teplem navrch. To nejnovější, co existuje.")),
        ("Noktovizní modul k puškohledu", "Termovizní modul k puškohledu"), "Příslušenství k puškohledu"),
    "hungarian": (
        ("{} éjjellátó szemüveg", "{} hőkamerás szemüveg", "{} fúziós szemüveg"),
        (("1. generáció", "Szovjet harckocsivezetők szemüvege. Sötét, szemcsés kép, és egy infralámpa, amelyet bárki meglát."),
         ("2. generáció", "Amerikai szemüveg a hetvenes évekből. Jobb a csillagfénynél, rosszabb egy zseblámpánál."),
         ("3. generáció", "Egy cső mindkét szemnek. Holdfénynél tiszta képet ad."),
         ("3. generáció, két cső", "Két cső a legjobbak közül. Bármely éjszaka tiszta képet ad."),
         ("Hőkamera, 160 x 120", "A hőt mutatja, durván és lassan. Nem bocsát ki fényt."),
         ("Hőkamera, 320 x 240", "A hőt mutatja, élesen és folyamatosan. Nem bocsát ki fényt."),
         ("Éjjellátó és hőkamera", "Éjjellátás, rajta a hőképpel. A legújabb, ami létezik.")),
        ("Éjjellátó modul távcsőhöz", "Hőkamera modul távcsőhöz"), "Távcsőkiegészítő"),
    "russian": (
        ("Прибор ночного видения {}", "Тепловизор {}", "Комбинированный прибор {}"),
        (("1-е поколение", "Очки советского механика-водителя. Тёмная зернистая картинка и инфракрасная фара, которую видно всем."),
         ("2-е поколение", "Американские очки семидесятых годов. Лучше света звёзд, хуже фонаря."),
         ("3-е поколение", "Одна трубка на оба глаза. Чёткая картинка при луне."),
         ("3-е поколение, две трубки", "Две лучшие трубки, какие можно купить. Чёткая картинка в любую ночь."),
         ("Тепловизор, 160 x 120", "Показывает тепло, грубо и медленно. Света не даёт."),
         ("Тепловизор, 320 x 240", "Показывает тепло, чётко и плавно. Света не даёт."),
         ("Ночное видение и тепловизор", "Ночное видение с тепловой картинкой поверх. Новее не бывает.")),
        ("Ночной модуль для прицела", "Тепловизионный модуль для прицела"), "Принадлежность для прицела"),
    "japanese": (
        ("{} 暗視ゴーグル", "{} 熱感知ゴーグル", "{} 複合ゴーグル"),
        (("第1世代", "ソ連戦車操縦手用。映像は暗く粗く、赤外線ランプは誰の目にも見える。"),
         ("第2世代", "70年代の米国製。星明かりよりはまし、懐中電灯には劣る。"),
         ("第3世代", "1本の管を両目で見る。月夜なら鮮明。"),
         ("第3世代 双眼", "最高級の管が2本。どんな夜でも鮮明。"),
         ("熱感知 160 x 120", "熱を映すが、粗くて遅い。光は出さない。"),
         ("熱感知 320 x 240", "熱を鮮明かつ滑らかに映す。光は出さない。"),
         ("暗視と熱感知", "暗視映像に熱を重ねて映す。最新型。")),
        ("スコープ用暗視モジュール", "スコープ用熱感知モジュール"), "スコープ用アクセサリー"),
    "chinese": (
        ("{} 夜视仪", "{} 热成像仪", "{} 融合夜视仪"),
        (("第一代", "苏联坦克驾驶员用。画面昏暗粗糙，红外灯谁都看得见。"),
         ("第二代", "七十年代的美国货。胜过星光，不如手电筒。"),
         ("第三代", "一支管供双眼观看。有月光时很清晰。"),
         ("第三代 双管", "两支市面上最好的管。任何夜晚都清晰。"),
         ("热成像 160 x 120", "显示热源，粗糙而缓慢。不发光。"),
         ("热成像 320 x 240", "显示热源，清晰而流畅。不发光。"),
         ("夜视与热成像", "夜视画面叠加热源。最新的装备。")),
        ("瞄准镜夜视模块", "瞄准镜热成像模块"), "瞄准镜配件"),
}


def devices():
    """(shop id, Items id, label, kind) by Device, and the shop ids of the modules and
    sights, from src/devices.h; the kind is 0
    for night vision, 1 for thermal and 2 for both."""
    text = (ROOT / "src" / "devices.h").read_text(encoding="utf-8")
    rows = re.findall(r'^\s*\{"([^"]+)", "([^"]+)", "([^"]+)", (.*)$', text, re.M)
    modules = re.findall('"([^"]+)"', re.search(r'kModuleIds\[\] = \{"", (.*?)\};', text)[1])
    assert len(rows) == len(DEVICES)
    return [(shop, item, label, 2 if "Mode::Fusion" in rest else 1 if "Mode::NightVision" not in rest else 0)
            for shop, item, label, rest in rows], modules


class Game:
    """The retail files, taken out of the archives and decoded in a folder of our own."""

    def __init__(self, game, jackall, work):
        self.data, self.jackall, self.work = pathlib.Path(game) / "Data_Win32", shlex.split(jackall), work

    def run(self, *arguments):
        done = subprocess.run([*self.jackall, *map(str, arguments)], capture_output=True, text=True)
        if done.returncode != 0:
            raise SystemExit("jackall-cli %s\n%s%s" % (" ".join(map(str, arguments)), done.stdout, done.stderr))

    def files(self, archive, wanted):
        """Every file of the archive whose path holds `wanted`. The patch is the game's own, not a mod's."""
        out = self.work / archive.replace("/", "_") / re.sub(r"\W", "_", wanted)
        index = self.data / (archive + ".fat")
        if archive == "patch" and (self.data / "patch.fat.vanilla").exists():
            index = self.work / "vanilla.fat"
            if not index.exists():
                for kind in ("fat", "dat"):
                    shutil.copyfile(self.data / ("patch.%s.vanilla" % kind), self.work / ("vanilla." + kind))
        self.run("archive", "extract", index, "--names", "--filter", wanted, "-o", out)
        return sorted(p for p in out.rglob("*") if p.is_file())


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def crc(text):
    return "%08X" % zlib.crc32(text.encode())


def key(name):
    return "WEAPONBAZAAR_NIGHTVISION_" + name.upper()


def shop(game, layer, items):
    """The retail shop with ours after its last item. JackAll merges it with another mod's item by item, and takes
    an item that is not there as one taken out, so every retail one stays."""
    config = game.files("patch", "gamemodesconfig.xml")[0].read_text(encoding="utf-8")
    block = re.search(r"[ \t]*<WeaponBazaar>.*?</WeaponBazaar>", config, re.S).group(0)
    lines = ['            <Item category="equipment" subcategory="accessory" name="%s" nameOasis="%s_NAME" '
             'descriptionOasis="%s_DESCRIPTION" availability="%d" needsUnlock="0" cost="%d" %sbonus="none" '
             'unlockUpgrade="0" icon="%s"/>' % (shop_id, key(name), key(name), act, cost,
                                                "".join('dependencyItem="%s" ' % item for item in needs), icon(name))
             for shop_id, (name, cost, act, *needs) in items]
    end = block.rindex("</WeaponBazaar>")
    end = block.rindex("\n", 0, end) + 1
    write(layer / "engine/gamemodes/gamemodesconfig.xml/WeaponBazaar.xml",
          block[:end] + "\n".join(lines) + "\n" + block[end:].rstrip() + "\n")


def strings(layer, language, sections):
    quote = {"&": "&amp;", "<": "&lt;", '"': "&quot;"}
    out = ["<oasisstrings>"]
    for section, entries in sections:
        out.append('  <section name="%s">' % section)
        out += ['    <string enum="%s" value="%s" />' % (enum, "".join(quote.get(c, c) for c in value))
                for enum, value in entries]
        out.append("  </section>")
    write(layer / "languages" / language / "oasisstrings.fragment.xml", "\n".join(out + ["</oasisstrings>", ""]))


def bounds(game, model):
    """The model's box, from its own vertices."""
    obj = game.work / (model.stem + ".obj")
    game.run("xbg", "export", model, "-o", obj)
    points = [tuple(map(float, line.split()[1:4])) for line in obj.read_text().splitlines() if line.startswith("v ")]
    return ["%g,%g,%g" % tuple(limit(axis) for axis in zip(*points)) for limit in (min, max)]


def value(text, field, kind, new):
    text, count = re.subn(r'(<value name="%s" type="%s">)[^<]*' % (field, kind), lambda m: m[1] + new, text)
    assert count == 1, field
    return text


def drawn_as(text, game, name, model, entity_id, part=""):
    """A retail archetype of one mesh under a name and an id of ours, drawn as one of our models."""
    path = r"graphics\objects\nightvision\{0}\{0}".format(model) + part
    return drawn_from(text, name, entity_id, path, "BODY", bounds(game, GOGGLES / (path.replace("\\", "/") + ".xbg")))


def drawn_from(text, name, entity_id, path, node, box):
    """The same of any model, whose first node is given and its box."""
    low, high = box
    text = value(text, "Name", "String", name.partition(".")[2])
    text = value(text, "hidName", "String", name)
    text = value(text, "disEntityId", "Int64", str(entity_id))
    for field, new in (("fileName", path + ".xml"), ("objModel", path + ".xbg"),
                       ("hidNodeName", node), ("hidNodeNameLOD0", node + "_LOD0")):
        text = value(value(text, "text_" + field, "String", new), field, "Hash", crc(new))
    text = value(text, "bAllowCullBySize", "Bool", "False")
    text, count = re.subn(r'(<component class="GraphicComponent"[^>]*>).*?( *</component>)', lambda m: (
        '{0}\n                  <object index="0" boneName="{5}_LOD0" bboxMin="{2}" bboxMax="{3}" />\n'
        '                  <resource fileName="{4}.xbg" bboxMin="{2}" bboxMax="{3}" />\n'
        '                  <skeleton name="{5}" pos="0,0,0" rot="1,-0,-0,-0" />\n{1}'
    ).format(m[1], m[2], low, high, path, node), text, count=1, flags=re.S)
    assert count == 1
    return text


def pickup(tape, game, index, model, bought=False):
    """The Predecessor's tape, a mission pickup that stays in the save, drawn as one of ours. One `bought` lies in the
    armoury's crate, which src/crate.cpp fills afresh, and no save may keep it."""
    text = drawn_as(tape, game, "OA_MissionPickups.MissionPickups.NightVision_%s%s" % (model, "_bought" if bought else ""), model,
                    CRATE_ID + 1 + index if bought else FIRST_ENTITY_ID + index)
    if bought:
        text = value(text, "selLevel", "UInt32", "0")
    # Lit and glinting as a placed pickup is.
    text = value(text, "olgLightGroup", "Hash", "00000081")
    text = value(text, "bBehaveLikeAPickup", "Bool", "True")
    # Which device it is, for the plugin.
    text, count = re.subn(r"\n( *)</object>\n *</object>\n *</object>\s*$", lambda m: (
        '\n{0}  <object type="CFCSEDataComponent">\n{0}    <object type="NightVision.Device">\n'
        '{0}      <value name="Int" type="Int32">{1}</value>\n{0}    </object>\n{2}{0}  </object>'
    ).format(m[1], index, '{0}    <object type="NightVision.Bought">\n{0}      <value name="Int" type="Int32">1</value>\n{0}    </object>\n'
             .format(m[1]) if bought else "") + m[0].rstrip() + "\n", text)
    assert count == 1
    # What is left of the tape is the solid it is touched by, about the size of a pair of goggles.
    assert set(re.findall(r"[^\\>\"]*ictaphone\.\w+", text)) == {"Dictaphone.hkx", "dictaphone.hkx"}
    return text


def crate(retail):
    """The game's open crate of assault rifles with nothing in it, which stands and is seen, and no more. Only the library
    that the game never opens has it."""
    text = value(retail, "Name", "String", "Crate")
    text = value(text, "hidName", "String", "NightVision.Crate")
    text = value(text, "disEntityId", "Int64", str(CRATE_ID))
    for component in ("CPickupContainer", "CPickupContainerNetworkComponent", "CPersistComponent"):
        text, count = re.subn(r'( *)<object type="%s">\n.*?\n\1</object>\n' % component, "", text, flags=re.S)
        assert count == 1, component
    return text


def held(plain, game, entity_id, name, model, part=""):
    """A map icon, the plainest entity the game has with a model, lit and shadowed as a gun is."""
    return lit(drawn_as(plain, game, "NightVision." + name, model, entity_id, part))


def lit(text):
    for field in ("bCastShadow", "bReceiveShadow", "bCastAmbientShadow"):
        text = value(text, field, "Bool", "True")
    return value(text, "olgLightGroup", "Hash", GUN_LIGHTS)


def parted(text, model):
    """The same with an entry for each part of the model, which src/scope.cpp shows some of."""
    data = (GOGGLES / "graphics/objects/nightvision" / model / (model + ".xbg")).read_bytes()
    return with_parts(text, sorted({name.decode() for name in re.findall(rb"((?:BODY|RAIL|LOW|HIGH|WOOD|TUBE)\d?)_LOD0", data)}))


def cover_optics(plain, entity_id):
    """Weapon Customization's own two optics on the M249, by themselves, for its cover to carry (src/scope.cpp)."""
    text = drawn_from(plain, "NightVision.CoverOptics", entity_id, r"graphics\weapons\weaponcustomization\m249_parts", "M249",
                      ("-0.024,0.078,0.155", "0.018,0.179,0.212"))
    return with_parts(lit(text), ["HOLO", "SCOPE_AR16"])


def with_parts(text, parts):
    """An entry for each: the engine draws an entry as one, and one without a mesh's name is the whole model."""
    whole = re.compile(r'( *)<object type="object">\n.*?\n\1</object>\n', re.S)
    assert len(parts) > 1 and len(whole.findall(text)) == 1

    def entry(index, part):
        one = value(whole.search(text)[0], "hidIndex", "UInt32", str(index))
        one = value(one, "hidMeshName", "String", part)
        one = value(one, "text_hidNodeNameLOD0", "String", part + "_LOD0")
        return value(one, "hidNodeNameLOD0", "Hash", crc(part + "_LOD0"))
    return whole.sub(lambda _: "".join(entry(index, part) for index, part in enumerate(parts)), text)


def archetypes(game):
    on_the_gun = [(model, name) for rows, names in ((SCOPE_MODULES, ON_THE_GUN), (SIGHTS, SIGHTS_ON_THE_GUN)) for (model, *_), name in zip(rows, names, strict=True)]
    for world in ("world1", "world2"):
        def library(name):
            path = game.files("worlds/worlds", world + r"\generated\%s.fcb" % name)[0]
            game.run("fcb", "decode", path)
            return path.with_suffix(".xml").read_text(encoding="utf-8")

        text = library("entitylibrary")
        first_night = CRATE_ID + 1 + len(DEVICES) + len(SIGHTS) + len(SWITCHES) + 3 * len(on_the_gun) + len(KNOBS) + len(DIALS) + len(LATER)
        for entity_id in range(FIRST_ENTITY_ID, first_night + 2 * len(NIGHT_SIGHTS) + 1):
            assert '"disEntityId" type="Int64">%d<' % entity_id not in text

        def retail(name, text=text):
            at = text.index('"hidName" type="String">%s<' % name)
            start = text.rindex('    <object hash="256A1FF9">', 0, at)
            return text[start:text.index("\n    </object>", start) + len("\n    </object>\n")]

        folder = pathlib.Path("worlds") / world / "generated/entitylibrary.fcb"
        tape = retail("OA_MissionPickups.MissionPickups.PartnerMissionTape")
        for index, (model, _, _) in enumerate(DEVICES):
            for bought in (False, True):
                write(GOGGLES / folder / "OA_MissionPickups/MissionPickups" / ("NightVision_%s%s.xml" % (model, "_bought" if bought else "")),
                      pickup(tape, game, index, model, bought))
        write(GOGGLES / folder / "NightVision/Crate.xml", crate(retail("pickups.WeaponsCrate.AK47Crate", library("entitylibrary_full"))))
        plain = retail("gadgets.ObjectiveIcons.Diamond")
        first_module, first_sight = FIRST_ENTITY_ID + len(DEVICES), CRATE_ID + 1 + len(DEVICES)
        for first, rows, names in ((first_module, SCOPE_MODULES, ON_THE_GUN), (first_sight, SIGHTS, SIGHTS_ON_THE_GUN)):
            for index, ((model, *_), name) in enumerate(zip(rows, names, strict=True)):
                text = held(plain, game, first + index, name, model)
                write(MODULES / folder / "NightVision" / (name + ".xml"), parted(text, model))
        worn = [(model, part) for model, _, _ in DEVICES for part in WORN]
        for first, pieces in ((first_module + len(SCOPE_MODULES), worn), (first_sight + len(SIGHTS), SWITCHES),
                              (first_sight + len(SIGHTS) + len(SWITCHES) + len(on_the_gun), KNOBS + DIALS),
                              (first_sight + len(SIGHTS) + len(SWITCHES) + 3 * len(on_the_gun) + len(KNOBS) + len(DIALS), LATER)):
            for index, (model, part) in enumerate(pieces):
                name = "Worn_%s_%s" % (model, part)
                write(GOGGLES / folder / "NightVision" / (name + ".xml"), held(plain, game, first + index, name, model, "_" + part))
        for index, ((model, *_), name) in enumerate(zip(NIGHT_SIGHTS, NIGHT_SIGHTS_ON_THE_GUN, strict=True)):
            write(MODULES / folder / "NightVision" / (name + ".xml"), parted(held(plain, game, first_night + index, name, model), model))
            write(MODULES / folder / "NightVision" / (name + "_switch.xml"),
                  held(plain, game, first_night + len(NIGHT_SIGHTS) + index, name + "_switch", model, "_switch"))
        write(MODULES / folder / "NightVision/CoverOptics.xml", cover_optics(plain, first_night + 2 * len(NIGHT_SIGHTS)))
        # Their own buttons or knob, which move; the night vision module has the one knob.
        for index, (model, name) in enumerate(on_the_gun):
            write(MODULES / folder / "NightVision" / (name + "_switch.xml"),
                  held(plain, game, first_sight + len(SIGHTS) + len(SWITCHES) + index, name + "_switch", model, "_switch"))
            for number, part in enumerate(("_up", "_down") if model != "module_nv" else ()):
                last = first_sight + len(SIGHTS) + len(SWITCHES) + len(on_the_gun) + len(KNOBS) + len(DIALS)
                write(MODULES / folder / "NightVision" / (name + part + ".xml"), held(plain, game, last + 2 * index + number, name + part, model, part))


def picture(name):
    # A device's goes by its number, as the picker's does; a module's by its model.
    numbers = {model: str(number) for number, (model, _, _) in enumerate(DEVICES)}
    return ROOT / "assets" / "icons" / (numbers.get(name, name) + ".png")


def icon(name):
    # No picture is how the shop shows every other row of its Equipment tab.
    return "hud_icon_" + name if picture(name).exists() else "i_"


def pictures(game, layer, names):
    """The shop's picture of an item is a material of ui/hud.mgb: ours is added to each of the game's ten."""
    from PIL import Image, ImageOps  # only a run with new pictures needs it

    names = [name for name in names if picture(name).exists()]
    if not names:
        return
    folder = "hud/icons_nightvision"
    for name in names:
        image = Image.open(picture(name)).convert("RGBA")
        image = image.crop(image.getchannel("A").getbbox())
        # Light grey, as the game's own are white: it adds them to what is behind.
        cover = image.getchannel("A")
        grey = ImageOps.autocontrast(image.convert("L"), cutoff=2, mask=cover.point(lambda a: 255 * (a > 128)))
        image = Image.merge("RGBA", [grey.point(lambda v: round(95 + 160 * (v / 255) ** 0.75))] * 3 + [cover])
        image.thumbnail((128, 32), Image.LANCZOS)
        whole = Image.new("RGBA", (128, 32), (255, 255, 255, 0))
        whole.paste(image, ((128 - image.width) // 2, (32 - image.height) // 2))
        dds = game.work / (name + ".dds")
        whole.save(dds, pixel_format="DXT5")
        # Pillow gives a row's bytes where the whole picture's belong, and the game reads no more than it is told.
        data = bytearray(dds.read_bytes())
        data[20:24] = (len(data) - 128).to_bytes(4, "little")
        dds.write_bytes(data)
        target = layer / "ui/textures" / folder / ("hud_icon_%s.xbt" % name)
        target.parent.mkdir(parents=True, exist_ok=True)
        game.run("xbt", "build", dds, "-o", target)
    rows = "".join('    <Material name="hud_icon_%s" texture="\\textures\\%s\\hud_icon_%s.png" REGION="0 0 1 1" />\n'
                   % (name, folder.replace("/", "\\"), name) for name in names)
    lists = {f.parent.parent.name + f.parent.parent.parent.name: f
             for archive in ("common", "patch") for f in game.files(archive, r"ui\_depload.xml")}
    for hud in (f for f in game.files("common", r"ui\hud.mgb") if f.name == "hud.mgb"):
        xml = hud.with_suffix(".xml")
        game.run("mgb", "decode", hud, "-o", xml)
        text = xml.read_text(encoding="utf-8")
        at = text.index('    <Material name="hud_icon_ithaca"')
        write(xml, text[:at] + rows + text[at:])
        game.run("mgb", "verify", xml)
        pack = hud.relative_to(next(p for p in hud.parents if p.name == "localized"))
        game.run("mgb", "fragments", xml, "--base", hud, "--out", layer / "ui/localized" / pack)
        # A picture that is not among what the package has loaded with it is drawn before it is read, as whatever was read last.
        resource = re.search(r'\t<CMagmaConfigUIResource ID="[^"]*\\hud\.mgb\.desc" crc_ID="(\d+)".*?\n(?=\t</CMagmaConfigUIResource>)',
                             lists[hud.parent.parent.name + hud.parent.parent.parent.name].read_text(encoding="utf-8"), re.S)
        files = ["ui\\textures\\%s\\hud_icon_%s.xbt" % (folder.replace("/", "\\"), name) for name in names]
        write(layer / "ui/localized" / pack.with_name("_depload.xml") / ("hud.mgb.desc.%s.xml" % resource[1]),
              resource[0] + "".join('\t\t<CTextureResource ID="%s" crc_ID="%d" />\n' % (file, zlib.crc32(file.encode())) for file in files)
              + "\t</CMagmaConfigUIResource>\n")


def answers(game):
    """The names of a page's buttons, and what each says, are in a file beside the package, read whole: so it has the messages of
    both layers. A page that is not there has a button that closes the page and not the message box, and the player is stuck."""
    for file in (f for f in game.files("common", r"ui\weapon_bazaar.mgb") if f.name == "weapon_bazaar.mgb.desc"):
        text = file.read_text(encoding="utf-8")
        first = re.search(r"([ \t]*)<MESSAGEBOX_BAZAAR_AD1>.*?</MESSAGEBOX_BAZAAR_AD1>\r?\n", text, re.S)
        assert "Generic;OK" in first[0]
        ours = "".join(first[0].replace("BAZAAR_AD1", "BAZAAR_NV%d" % n) for n in range(1, len(PAGES) + 1))
        write(GOGGLES / "ui/localized" / file.relative_to(next(p for p in file.parents if p.name == "localized")),
              text[:first.end()] + ours + text[first.end():])


def check_buttons(text):
    """Each message's button closes the page it is on, or the player is left with one that cannot be closed."""
    pages = re.findall(r'^ *<Area slot="101" [^\n]*\n *<USERDATA name="([^"]+)">(.*?)\n    </Area>\n', text, re.S | re.M)
    used = [(name, area) for name, page in pages for area in re.findall(r'AREA="([^"]+)" ISUSINGDUPLICATEDAREA="true"', page)]
    for name, area in used:
        button = re.search(r'\n    <Area slot="99" [^\n]*\n *<USERDATA name="%s">.*?\n    </Area>\n' % re.escape(area), text, re.S)
        closed = re.findall(r'<LINK slot="101" LASTOBJECTTYPE="Page" IDS="\S+ ([^"]+)" />', button[0]) if button else []
        if "Continue" in (button[0] if button else ""):
            assert closed == [name], "%s's button closes %s" % (name, closed)
    ours = [name for name, _ in used if "_NV" in name]
    assert ours and len(ours) == len(set(ours)), ours


def adverts(game, layer, numbers):
    """The shop computer's messages, by their numbers in PAGES: each one of the game's own pages over again in ui/weapon_bazaar.mgb,
    under a name of ours, with our words and pictures. src/pages.cpp shows them."""
    def own(match, number, pictures=None):
        page = match[0].replace('STRING="COMPUTER_ADVERT_01"', 'STRING="COMPUTER_ADVERT_NV%d"' % number)
        page = page.replace("#" + row["id"], "MESSAGEBOX_BAZAAR_NV%d" % number)
        page = page.replace("#" + button["id"], "MESSAGEBOX_BAZAAR_NV%d_BUTTON" % number)
        if pictures:
            left = iter(pictures)
            def drawn(element):
                name = next(left, None)
                return "" if name is None else re.sub(r'(MATERIALLINK present="true" id=)"[^"]*"', r'\1"hud_icon_%s"' % name, element[0])
            page, count = re.subn(r' *<Element slot="74" type="Image".*?</Element>\n', drawn, page, flags=re.S)
            assert count == 4
        return page

    for bazaar in (f for f in game.files("common", r"ui\weapon_bazaar.mgb") if f.name == "weapon_bazaar.mgb"):
        xml = bazaar.with_suffix(".xml")
        game.run("mgb", "decode", bazaar, "-o", xml)
        text = xml.read_text(encoding="utf-8")
        first = zlib.crc32(b"MESSAGEBOX_BAZAAR_AD1")
        row = re.search(r'( *)<GENERICOBJECT name="#%08X">\n.*?#(?P<id>\w+)" />\n\1</GENERICOBJECT>\n' % first, text, re.S)
        page = re.search(r'( *)<Area slot="101" [^\n]*\n *<USERDATA name="#(?P<id>%s)">.*?\n\1</Area>\n' % row["id"], text, re.S)
        # The page's button is an area of its own, which says what page it closes.
        used, = re.findall(r'AREA="#(\w+)" ISUSINGDUPLICATEDAREA="true"', page[0])
        button = re.search(r'( *)<Area slot="99" [^\n]*\n *<USERDATA name="#(?P<id>%s)">.*?\n\1</Area>\n' % used, text, re.S)
        buttons = "".join(own(button, n) for n in numbers)
        rows = "".join(own(row, n).replace("#%08X" % first, "MESSAGEBOX_BAZAAR_NV%d" % n) for n in numbers)
        pages = "".join(own(page, n, PAGES[n - 1][0]) for n in numbers)
        # The table of names is behind the pages, and they behind their buttons.
        assert button.end() < page.start() and page.end() < row.start()
        text = (text[:button.end()] + buttons + text[button.end():page.end()] + pages + text[page.end():row.end()] + rows + text[row.end():])
        check_buttons(text)
        write(xml, text)
        game.run("mgb", "verify", xml)
        pack = bazaar.relative_to(next(p for p in bazaar.parents if p.name == "localized"))
        game.run("mgb", "fragments", xml, "--base", bazaar, "--out", layer / "ui/localized" / pack)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True)
    parser.add_argument("--jackall", required=True)
    options = parser.parse_args()
    goggles, module_ids = devices()

    # Everything but the models, which art/ makes.
    for layer in (GOGGLES, MODULES):
        for folder in ("engine", "languages", "worlds", "ui"):
            shutil.rmtree(layer / folder, ignore_errors=True)
    with tempfile.TemporaryDirectory() as work:
        game = Game(options.game, options.jackall, pathlib.Path(work))
        shop(game, GOGGLES, [(shop_id, row) for (shop_id, _, _, _), row in zip(goggles, DEVICES)])
        shop(game, MODULES, list(zip(module_ids, SCOPE_MODULES + SIGHTS + NIGHT_SIGHTS, strict=True)))
        said = {layer: [n for n, (_, of_modules) in enumerate(PAGES, 1) if of_modules == (layer is MODULES)] for layer in (GOGGLES, MODULES)}
        for language, (names, texts, module_names, module_line) in WORDS.items():
            messages = {layer: ("Tutorial", [("COMPUTER_ADVERT_NV%d" % n, ADVERTS[language][n - 1]) for n in numbers])
                        for layer, numbers in said.items()}
            bazaar, notes = [], []
            for (_, item, label, kind), (name, _, _), (line, note) in zip(goggles, DEVICES, texts, strict=True):
                bazaar += [(key(name) + "_NAME", names[kind].format(label.removeprefix("Thermal "))), (key(name) + "_DESCRIPTION", line)]
                notes.append((item + "_DESC", note))
            strings(GOGGLES, language, [("WeaponBazaar", bazaar), ("InventoryItems", notes), messages[GOGGLES]])
            strings(MODULES, language, [("WeaponBazaar", [
                entry for (name, *_), (text, line) in zip(SCOPE_MODULES + SIGHTS + NIGHT_SIGHTS, [(text, module_line) for text in module_names]
                                                          + list(SIGHT_WORDS[language]) + [(text, line) for text, (_, line) in zip(NIGHT_WORDS[language], SIGHT_WORDS[language])], strict=True)
                for entry in ((key(name) + "_NAME", text), (key(name) + "_DESCRIPTION", line))]), messages[MODULES]])
        archetypes(game)
        pictures(game, GOGGLES, [name for name, _, _ in DEVICES])
        pictures(game, MODULES, [name for name, *_ in SCOPE_MODULES + SIGHTS + NIGHT_SIGHTS])
        answers(game)
        for layer, numbers in said.items():
            adverts(game, layer, numbers)


if __name__ == "__main__":
    main()
