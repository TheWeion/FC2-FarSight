"""The words of the shop's thermal sights and of the messages its computer shows, by language, in the voice of the game's own."""

# The NATO sight and the Warsaw Pact one: the name and the shop's line under it.
SIGHTS = {
    "english": (("AN/PAS-23 Thermal Sight", "For NATO guns with a Holo Sight"),
                ("Katran-2 Thermal Sight", "For Warsaw Pact guns with a Holo Sight")),
    "french": (("Viseur thermique AN/PAS-23", "Pour armes OTAN à viseur holographique"),
               ("Viseur thermique Katran-2", "Pour armes du Pacte de Varsovie à viseur holographique")),
    "german": (("Wärmebildvisier AN/PAS-23", "Für NATO-Waffen mit Holovisier"),
               ("Wärmebildvisier Katran-2", "Für Warschauer-Pakt-Waffen mit Holovisier")),
    "italian": (("Mirino termico AN/PAS-23", "Per armi NATO con mirino olografico"),
                ("Mirino termico Katran-2", "Per armi del Patto di Varsavia con mirino olografico")),
    "spanish": (("Mira térmica AN/PAS-23", "Para armas OTAN con mira holográfica"),
                ("Mira térmica Katran-2", "Para armas del Pacto de Varsovia con mira holográfica")),
    "polish": (("Celownik termowizyjny AN/PAS-23", "Do broni NATO z celownikiem holo"),
               ("Celownik termowizyjny Katran-2", "Do broni Układu Warszawskiego z celownikiem holo")),
    "czech": (("Termovizní zaměřovač AN/PAS-23", "Pro zbraně NATO s holografickým zaměřovačem"),
              ("Termovizní zaměřovač Katran-2", "Pro zbraně Varšavské smlouvy s holografickým zaměřovačem")),
    "hungarian": (("AN/PAS-23 hőkamerás irányzék", "Holografikus irányzékkal szerelt NATO-fegyverekhez"),
                  ("Katran-2 hőkamerás irányzék", "Holografikus irányzékkal szerelt VSZ-fegyverekhez")),
    "russian": (("Тепловизионный прицел AN/PAS-23", "Для оружия НАТО с голографическим прицелом"),
                ("Тепловизионный прицел «Катран-2»", "Для оружия Варшавского договора с голографическим прицелом")),
    "japanese": (("AN/PAS-23 熱感知サイト", "ホロサイト付きNATO製銃器用"), ("カトラン2熱感知サイト", "ホロサイト付きワルシャワ条約機構製銃器用")),
    "chinese": (("AN/PAS-23 热成像瞄具", "用于装有全息瞄具的北约枪械"), ("卡特兰-2热成像瞄具", "用于装有全息瞄具的华约枪械")),
}

# Each page's pictures, up to four from left to right, and whether it is about what the scope modules' package sells.
PAGES = [(("pnv57e", "pvs5", "pvs7", "pvs15"), False), (("thermal160", "thermal320", "psq20"), False), (("pnv57e", "pvs5"), False),
         (("pvs15", "psq20", "thermal320"), False), (("module_nv", "module_thermal"), True), (("sight_nato", "sight_soviet"), True)]

ADVERTS = {
    "english": (
        "The night belongs to whoever can see in it. Our Night Vision Goggles run from Soviet tank surplus to the two-tube AN/PVS-15, and the price buys you a cleaner picture. Save them for after dark, though: daylight washes the picture out.",
        "No moon? No lamp? A man still gives off heat. Thermal Goggles show people, running engines and guns that have just been fired, by day or by night. They give off no light of their own, so nobody will see you looking. Fog and heavy rain shorten their reach.",
        "Seeing is half the job. Not being seen is the other half. Old goggles light the view with an infrared lamp, and every tube throws some light back on your face. Soldiers will notice. Newer goggles give you away less, and thermals not at all.",
        "Why choose? The AN/PSQ-20 lays heat over night vision, and shows either one alone. Whatever you buy, your goggles will be waiting in the open crate at the Armoury next door. Carry as many pairs as you like, and wear the one that suits the night.",
        "Own a good scope? Make it work nights. The Night Vision and Thermal Scope Modules clamp on in front of any magnifying scope, and one of each serves every rifle you have. They work through goggles too, so you can watch the camp and still make the shot.",
        "A red dot shows you your own aim. A Thermal Sight shows you theirs. The AN/PAS-23 fits NATO guns, the Katran-2 their Warsaw Pact cousins, wherever a Holo Sight goes. A red dot gives off no heat, so with Thermal Goggles on, you will not see it. These you will."),
    "french": (
        "La nuit appartient à ceux qui y voient. Nos lunettes de vision nocturne vont du surplus de char soviétique à l'AN/PVS-15 à deux tubes : plus vous payez, plus l'image est nette. Gardez-les pour la nuit tombée, car le jour noie l'image.",
        "Pas de lune ? Pas de lampe ? Un homme dégage toujours de la chaleur. Les lunettes thermiques montrent les gens, les moteurs qui tournent et les armes qui viennent de tirer, de jour comme de nuit. Elles n'émettent aucune lumière : personne ne vous verra. Le brouillard et la pluie réduisent leur portée.",
        "Voir, c'est la moitié du travail. Ne pas être vu, c'est l'autre. Les vieilles lunettes éclairent la scène avec une lampe infrarouge, et chaque tube renvoie un peu de lumière sur votre visage. Les soldats le remarquent. Les modèles récents vous trahissent moins, les thermiques pas du tout.",
        "Pourquoi choisir ? L'AN/PSQ-20 superpose la chaleur à la vision nocturne, et montre aussi l'une sans l'autre. Quel que soit votre achat, vos lunettes vous attendront dans la caisse ouverte de l'armurerie voisine. Emportez-en autant que vous voulez, et portez celles qui conviennent à la nuit.",
        "Une bonne lunette de tir ? Faites-la travailler la nuit. Les modules nocturne et thermique se fixent devant toute lunette grossissante, et un seul de chaque suffit pour tous vos fusils. Ils marchent aussi à travers vos lunettes : surveillez le camp sans manquer votre tir.",
        "Un point rouge vous montre où vous visez. Un viseur thermique vous montre qui. L'AN/PAS-23 va sur les armes OTAN, le Katran-2 sur celles du Pacte de Varsovie, partout où se monte un viseur holographique. Un point rouge ne dégage pas de chaleur : avec des lunettes thermiques, vous ne le verrez pas."),
    "german": (
        "Die Nacht gehört dem, der in ihr sieht. Unsere Nachtsichtbrillen reichen vom sowjetischen Panzerbestand bis zur AN/PVS-15 mit zwei Röhren, und mehr Geld bringt ein klareres Bild. Heben Sie sie für die Dunkelheit auf: Tageslicht überstrahlt das Bild.",
        "Kein Mond? Keine Lampe? Ein Mensch gibt immer Wärme ab. Wärmebildbrillen zeigen Menschen, laufende Motoren und eben abgefeuerte Waffen, bei Tag und bei Nacht. Sie geben kein Licht ab, also sieht Sie niemand schauen. Nebel und starker Regen verkürzen die Reichweite.",
        "Sehen ist die halbe Arbeit. Nicht gesehen werden ist die andere Hälfte. Alte Brillen leuchten mit einer Infrarotlampe, und jede Röhre wirft etwas Licht auf Ihr Gesicht. Soldaten bemerken das. Neuere Brillen verraten Sie weniger, Wärmebildbrillen gar nicht.",
        "Warum wählen? Die AN/PSQ-20 legt Wärme über die Nachtsicht und zeigt auch beides einzeln. Was Sie auch kaufen, Ihre Brille wartet in der offenen Kiste in der Waffenkammer nebenan. Nehmen Sie so viele mit, wie Sie wollen, und tragen Sie die, die zur Nacht passt.",
        "Sie haben ein gutes Zielfernrohr? Machen Sie es nachttauglich. Nachtsicht- und Wärmebildmodul werden vor jedes vergrößernde Zielfernrohr geklemmt, und eines von jedem reicht für alle Ihre Gewehre. Sie arbeiten auch mit Brille: das Lager im Blick und trotzdem getroffen.",
        "Ein Rotpunkt zeigt, wohin Sie zielen. Ein Wärmebildvisier zeigt, auf wen. Das AN/PAS-23 passt auf NATO-Waffen, das Katran-2 auf die des Warschauer Pakts, überall, wo ein Holovisier sitzt. Ein Rotpunkt gibt keine Wärme ab: Mit einer Wärmebildbrille sehen Sie ihn nicht."),
    "italian": (
        "La notte è di chi ci vede. I nostri visori notturni vanno dai residuati dei carri sovietici all'AN/PVS-15 a due tubi, e spendendo di più si compra un'immagine più pulita. Teneteli però per il buio: la luce del giorno cancella l'immagine.",
        "Niente luna? Niente torcia? Un uomo emana comunque calore. I visori termici mostrano persone, motori accesi e armi che hanno appena sparato, di giorno e di notte. Non emettono luce, quindi nessuno vi vedrà guardare. Nebbia e pioggia forte ne accorciano la portata.",
        "Vedere è metà del lavoro. Non essere visti è l'altra metà. I vecchi visori illuminano la scena con una lampada a infrarossi, e ogni tubo riflette un po' di luce sul viso. I soldati se ne accorgono. I modelli nuovi vi tradiscono meno, quelli termici per niente.",
        "Perché scegliere? L'AN/PSQ-20 sovrappone il calore alla visione notturna, e mostra anche l'uno senza l'altra. Qualunque cosa compriate, il visore vi aspetterà nella cassa aperta dell'armeria qui accanto. Portatene quanti ne volete, e indossate quello adatto alla notte.",
        "Avete un buon mirino? Fatelo lavorare di notte. I moduli notturno e termico si fissano davanti a qualsiasi mirino con ingrandimento, e uno per tipo basta per tutti i vostri fucili. Funzionano anche attraverso i visori: tenete d'occhio il campo e non sbagliate il colpo.",
        "Un punto rosso mostra dove mirate. Un mirino termico mostra a chi. L'AN/PAS-23 va sulle armi NATO, il Katran-2 su quelle del Patto di Varsavia, ovunque si monti un mirino olografico. Un punto rosso non emana calore: con un visore termico non lo vedrete."),
    "spanish": (
        "La noche es de quien ve en ella. Nuestras gafas de visión nocturna van del excedente de tanques soviéticos a las AN/PVS-15 de dos tubos, y pagar más da una imagen más limpia. Guárdelas para cuando oscurezca: la luz del día borra la imagen.",
        "¿Sin luna? ¿Sin linterna? Un hombre siempre desprende calor. Las gafas térmicas muestran personas, motores en marcha y armas recién disparadas, de día y de noche. No emiten luz, así que nadie le verá mirar. La niebla y la lluvia fuerte acortan su alcance.",
        "Ver es la mitad del trabajo. Que no le vean es la otra mitad. Las gafas viejas alumbran con una lámpara infrarroja, y todo tubo refleja algo de luz en la cara. Los soldados se fijan. Las gafas nuevas le delatan menos, y las térmicas nada.",
        "¿Por qué elegir? Las AN/PSQ-20 superponen el calor a la visión nocturna, y muestran también cada una por separado. Compre lo que compre, sus gafas le esperarán en la caja abierta de la armería de al lado. Lleve cuantas quiera y póngase las que pida la noche.",
        "¿Tiene una buena mira? Hágala trabajar de noche. Los módulos nocturno y térmico se fijan delante de cualquier mira con aumento, y uno de cada sirve para todos sus rifles. También funcionan a través de las gafas: vigile el campamento sin fallar el tiro.",
        "Un punto rojo le muestra adónde apunta. Una mira térmica le muestra a quién. La AN/PAS-23 va en armas OTAN y la Katran-2 en las del Pacto de Varsovia, donde vaya una mira holográfica. Un punto rojo no desprende calor: con gafas térmicas no lo verá."),
    "polish": (
        "Noc należy do tego, kto w niej widzi. Nasze noktowizory to wszystko od demobilu z radzieckich czołgów po dwulampowy AN/PVS-15, a wyższa cena to czystszy obraz. Zachowaj je jednak na noc: światło dzienne prześwietla obraz.",
        "Nie ma księżyca? Nie ma lampy? Człowiek i tak oddaje ciepło. Termowizory pokazują ludzi, pracujące silniki i broń, z której właśnie strzelano, w dzień i w nocy. Same nie świecą, więc nikt nie zobaczy, że patrzysz. Mgła i ulewa skracają ich zasięg.",
        "Widzieć to połowa roboty. Druga połowa to nie dać się zobaczyć. Stare gogle oświetlają widok lampą podczerwieni, a każda lampa obrazu rzuca trochę światła na twarz. Żołnierze to zauważą. Nowsze gogle zdradzają cię mniej, a termowizory wcale.",
        "Po co wybierać? AN/PSQ-20 nakłada ciepło na obraz noktowizji i pokazuje też każde z osobna. Cokolwiek kupisz, gogle będą czekać w otwartej skrzyni w zbrojowni obok. Noś tyle par, ile chcesz, i zakładaj tę, która pasuje do nocy.",
        "Masz dobrą lunetę? Niech pracuje też w nocy. Moduł noktowizyjny i termowizyjny mocuje się przed każdą lunetą z powiększeniem, a po jednym wystarczy na wszystkie twoje karabiny. Działają też przez gogle: pilnuj obozu i nie chybiaj.",
        "Czerwona kropka pokazuje, gdzie celujesz. Celownik termowizyjny pokazuje, do kogo. AN/PAS-23 pasuje do broni NATO, a Katran-2 do broni Układu Warszawskiego, wszędzie tam, gdzie celownik holo. Kropka nie oddaje ciepła, więc w termowizorze jej nie zobaczysz."),
    "czech": (
        "Noc patří tomu, kdo v ní vidí. Naše noktovizory sahají od přebytků ze sovětských tanků po dvoutubusový AN/PVS-15 a za vyšší cenu dostanete čistší obraz. Nechte si je ale na tmu: denní světlo obraz přesvítí.",
        "Žádný měsíc? Žádná lampa? Člověk pořád vydává teplo. Termovizní brýle ukážou lidi, běžící motory i zbraně, ze kterých se právě střílelo, ve dne i v noci. Samy nesvítí, takže nikdo neuvidí, že se díváte. Mlha a silný déšť zkracují jejich dosah.",
        "Vidět je půl práce. Nebýt viděn je ta druhá půlka. Staré brýle si svítí infračervenou lampou a každý zesilovač vrhá trochu světla na tvář. Vojáci si toho všimnou. Novější brýle vás prozradí méně a termovizní vůbec.",
        "Proč si vybírat? AN/PSQ-20 klade teplo přes noční vidění a umí ukázat i každé zvlášť. Ať koupíte cokoli, brýle na vás budou čekat v otevřené bedně ve zbrojnici vedle. Noste jich, kolik chcete, a nasaďte si ty, které se k noci hodí.",
        "Máte dobrý puškohled? Ať pracuje i v noci. Noktovizní a termovizní modul se upne před každý zvětšující puškohled a od každého stačí jeden pro všechny vaše pušky. Fungují i přes brýle: hlídejte tábor a stejně trefte.",
        "Červená tečka ukáže, kam míříte. Termovizní zaměřovač ukáže, na koho. AN/PAS-23 sedí na zbraně NATO, Katran-2 na zbraně Varšavské smlouvy, všude, kam patří holografický zaměřovač. Tečka nevydává teplo, takže v termovizních brýlích ji neuvidíte."),
    "hungarian": (
        "Az éjszaka azé, aki lát benne. Éjjellátóink a szovjet harckocsikból maradt készlettől a kétcsöves AN/PVS-15-ig terjednek, és a magasabb ár tisztább képet jelent. De tartogassa őket sötétedés utánra: a nappali fény kiégeti a képet.",
        "Nincs hold? Nincs lámpa? Az ember akkor is hőt ad le. A hőkamerás szemüveg megmutatja az embereket, a járó motorokat és a frissen elsütött fegyvereket, éjjel-nappal. Fényt nem bocsát ki, így senki sem látja, hogy figyeli. A köd és a zápor csökkenti a hatótávját.",
        "Látni csak a munka fele. A másik fele az, hogy ne lássák meg. A régi szemüvegek infralámpával világítanak, és minden cső vet egy kis fényt az arcra. A katonák észreveszik. Az újabbak kevésbé árulják el, a hőkamerák egyáltalán nem.",
        "Minek választani? Az AN/PSQ-20 a hőképet az éjjellátásra vetíti, és külön is mutatja bármelyiket. Bármit vesz, a szemüveg a szomszédos fegyverraktár nyitott ládájában várja. Vigyen annyit, amennyit akar, és vegye fel azt, amelyik az éjszakához illik.",
        "Van egy jó távcsöve? Dolgozzon éjjel is. Az éjjellátó és a hőkamera modul bármely nagyító távcső elé felcsatolható, és egy-egy elég az összes puskájához. Szemüvegen át is működnek: figyelheti a tábort, és a lövés is betalál.",
        "A piros pont megmutatja, hová céloz. A hőkamerás irányzék azt, hogy kire. Az AN/PAS-23 a NATO-fegyverekre, a Katran-2 a Varsói Szerződés fegyvereire illik, ahová holografikus irányzék is kerülhet. A piros pont nem ad le hőt: hőkamerás szemüvegben nem látja."),
    "russian": (
        "Ночь принадлежит тому, кто в ней видит. Наши приборы ночного видения — от запасов советских танковых частей до двухтрубного AN/PVS-15, и чем дороже, тем чище картинка. Но берегите их для темноты: дневной свет засвечивает изображение.",
        "Нет луны? Нет фонаря? Человек всё равно излучает тепло. Тепловизоры показывают людей, работающие моторы и оружие, из которого только что стреляли, днём и ночью. Сами они не светят, и никто не заметит, что вы смотрите. Туман и ливень сокращают дальность.",
        "Видеть — половина дела. Вторая половина — не дать увидеть себя. Старые приборы подсвечивают себе инфракрасной фарой, и каждая трубка бросает немного света на лицо. Солдаты это заметят. Новые приборы выдают вас меньше, а тепловизоры — совсем нет.",
        "Зачем выбирать? AN/PSQ-20 накладывает тепло на ночное видение и показывает то и другое по отдельности. Что бы вы ни купили, прибор будет ждать в открытом ящике в оружейной по соседству. Носите сколько угодно и надевайте тот, что подходит к ночи.",
        "Есть хороший прицел? Пусть работает и ночью. Ночной и тепловизионный модули крепятся перед любым прицелом с увеличением, и по одному хватит на все ваши винтовки. Они работают и через очки: следите за лагерем и попадайте в цель.",
        "Красная точка показывает, куда вы целитесь. Тепловизионный прицел — в кого. AN/PAS-23 подходит к оружию НАТО, «Катран-2» — к оружию Варшавского договора, везде, где ставится голографический прицел. Точка не излучает тепла: в тепловизоре вы её не увидите."),
    "japanese": (
        "夜は、夜目の利く者のもの。当店の暗視ゴーグルは、ソ連戦車の放出品から双眼のAN/PVS-15まで。値が張るほど映像は鮮明です。ただし使うのは日没後に。昼の光では映像が白く飛んでしまいます。",
        "月も明かりもない？それでも人は熱を発します。熱感知ゴーグルは、人間、動いているエンジン、撃ったばかりの銃を昼夜問わず映し出します。光を出さないので、見ていることは誰にも気づかれません。霧と大雨では見える距離が縮みます。",
        "見ることは仕事の半分。見られないことが残りの半分。古いゴーグルは赤外線ランプで照らし、どの管もわずかに顔を照らします。兵士は気づきます。新しい型ほど目立たず、熱感知ならまったく気づかれません。",
        "なぜ選ぶ必要が？AN/PSQ-20は暗視映像に熱を重ね、片方だけでも映せます。お買い上げのゴーグルは、隣の武器庫の開いた木箱でお待ちしています。いくつでも持ち歩き、その夜に合うものをお使いください。",
        "良いスコープをお持ちですか？夜も働かせましょう。暗視モジュールと熱感知モジュールは、倍率のあるスコープならどれにも前から取り付けられ、1つずつあればすべてのライフルに使えます。ゴーグル越しでも使えます。",
        "赤い点は自分の狙いを示す。熱感知サイトは相手を示す。AN/PAS-23はNATO製、カトラン2はワルシャワ条約機構製の銃に、ホロサイトの代わりに付きます。赤い点は熱を出さないので、熱感知ゴーグルでは見えません。"),
    "chinese": (
        "黑夜属于看得见的人。本店的夜视仪从苏联坦克的库存货到双管的AN/PVS-15应有尽有，价钱越高，画面越干净。不过请留到天黑再用：白天的光线会让画面一片惨白。",
        "没有月亮？没有灯？人总会散发热量。热成像仪不分昼夜，都能显示人、运转的发动机和刚开过火的枪。它本身不发光，没有人会发现你在看。大雾和暴雨会缩短它的距离。",
        "看得见只是一半，不被看见是另一半。老式夜视仪靠红外灯照明，每支管也都会在你脸上映出一点光。士兵会注意到。越新的型号越不容易暴露你，热成像仪则完全不会。",
        "何必选择？AN/PSQ-20把热像叠加在夜视画面上，也能单独显示其中一种。无论买哪一款，你的货都会放在隔壁军械库打开的箱子里。想带几副就带几副，戴上最适合今夜的那一副。",
        "有一支好瞄准镜？让它夜里也能干活。夜视模块和热成像模块可以夹在任何放大瞄准镜前面，每种一个就够你所有的步枪使用。隔着夜视仪也能用：既能监视营地，又不会打偏。",
        "红点告诉你瞄着哪里，热成像瞄具告诉你瞄着谁。AN/PAS-23用于北约枪械，卡特兰-2用于华约枪械，凡是能装全息瞄具的都能装。红点不散发热量，戴着热成像仪时你看不见它。"),
}
