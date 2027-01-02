# Aetherguard style guide and credits

Select a style with `Combat::Equip`, passing the exact ID below, the lead side and the current gameplay time. Each file in [Movesets](Movesets/) extends [the base kit](Movesets/aetherguard.aeg) independently. The original `aetherguard:default` remains available. For example, `combat.Equip("ag_gate:iron_gate", Side::left, now);` selects Iron Gate with a left lead.

| Style ID | High punch | Low punch | High kick | Low kick | High / low guard |
|---|---|---|---|---|---|
| `ag_wing:centerline` | Straight | Rib punch | Front kick | Stomp | Tan sau / fut sau |
| `ag_karate:kyokushin` | Upper stepping punch | Body stepping punch | High roundhouse | Foot sweep | Jodan uke / gedan barai |
| `ag_thai:muay_thai` | Lead straight | Body hook | Push kick | Inside kick | High shell / shin check |
| `ag_gate:iron_gate` | Long punch | Short punch | Knee | Foot sweep | Posta frontale / porta di ferro |
| `ag_tai:yang` | Parry and punch | Punch down | Heel kick | Low lotus | Ward off / brush knee |
| `ag_hap:hapkido` | Inward knifehand | Palm heel | Side thrust | Low turn | Rolling block / low circle |
| `ag_jow:jow_ga` | Kwa Choi | Jong Choi | Snap kick | Low side kick | Crane wing / Kum Sao |
| `ag_mma:standup` | Range jab | Rib hook | Probe kick | Outer thigh | Elbow cover / low shell |
| `ag_turn:turning_gate` | Shomen | Chudan tsuki | Knee wheel | Ankle prop | Ikkyo rise / low receive |
| `ag_tkd:taekwondo` | Eolgul jireugi | Momtong jireugi | Dollyeo chagi | Ap chagi | Eolgul makgi / arae makgi |

**Reading the combos.** HP and LP mean high and low punch. HK and LK mean high and low kick. Arrows require hits unless a block or free link is specified. Tap again for each strike. A single press can buffer up to 190 ms ahead of a cancel. The low punch input includes body-height attacks. The input lanes, lead-side constraint, timings, damage, ranges and magitech transitions are Aetherguard design choices.

**Chain Lunge.** Use the dedicated binding from neutral, guard or any confirmed strike during its cancel window. During the pull, tap a strike or hold a guard. Each style changes one strike on arrival, described below. The other five inputs keep their neutral mappings. The last buffered strike takes precedence over guard. A failed pull discards the strike. A held guard can resume after recovery.

**Counters.** Hold the matching guard through contact, then press the indicated attack while still guarding. Windows start at the confirmed block. Outside the window the button gives the usual neutral attack. Switching guards clears the opportunity.

## Centerline · Wing Chun

- **Pressure** — HP → HP → HP gives three distinct contacts. If the first punch is blocked, try LP → HK. If the second is blocked, LK → LP changes level. The third punch ends the flurry.
- **Counter** — HP after a high block within 235 ms or low block within 195 ms gives a stepping punch.
- **Arrival** — HP starts with that stepping punch and can link into the second and third punches. [Centerline pack](Movesets/wing-chun.aeg)

Sam Fury’s single and triple punches, centerline concept, kick variations and high/low hand positions informed the short reach and fast cadence. Diana Mangoba illustrated the book. The game condenses the alternating-hand drill into three player-timed actions on the equipped lead. [Basic Wing Chun Training, PDF pp. 24–31, 41–43, 62–66, 83, 113–117 and 133](../../third_party_reference/basic-wing-chun-training-sam-fury-3545.pdf#page=24) · [Fight Encyclopedia, Kung Fu Strike](https://fightencyclopedia.com/techniques/strike/punch/kung-fu-strike)

After a high block, LP within 270 ms gives Bong Return. HP on hit continues with the second punch. After a low block, LP within 230 ms gives Pak Return. HP on hit continues with the stepping punch. The transitions adapt the arm shapes illustrated in Sam Fury’s [Basic Wing Chun Training, PDF pp. 37–39 and 44–46](../../third_party_reference/basic-wing-chun-training-sam-fury-3545.pdf#page=37). The [Scribd listing](https://www.scribd.com/doc/86924788/Wing-Chun-Kung-Fu-Complete-Manual) and [Complete Wing Chun by Robert Chu, René Ritchie and Y. Wu](https://books.google.com/books/about/Complete_Wing_Chun.html?id=CtKbGjP1XqUC) provided bibliographic context only. The public preview did not expose a full technique sequence.

## Taekwondo

- **Entries** — HP → LP → LK leads into a front kick. HK after a hit gives the roundhouse. HK after a block gives the push kick. LK follows a landed roundhouse with the side kick or a landed push kick with the front kick.
- **Counters** — High block → HP within 230 ms gives the rising punch. Low block → HK within 285 ms gives the side kick.
- **Arrival** — HK starts with the side kick. [Taekwondo pack](Movesets/taekwondo.aeg) · [Guard cancels and oxygen](EQUIPMENT.md#how-much-oxygen-a-move-uses)

Credit to Wikipedia contributors for the [List of taekwondo techniques](https://en.wikipedia.org/wiki/List_of_taekwondo_techniques) and Kukkiwon for [Chagi](https://www.kukkiwon.or.kr/eng/board/read?boardManagementNo=56&boardNo=1368&menuLevel=3&menuNo=73&page=1&searchCategory=&searchType=&searchWord=), [Jireugi](https://www.kukkiwon.or.kr/eng/board/read?boardManagementNo=56&boardNo=1366&menuLevel=3&menuNo=73&page=1&searchCategory=&searchType=&searchWord=) and [Makgi](https://m.kukkiwon.or.kr/eng/board/read?boardManagementNo=56&boardNo=1365&menuLevel=3&menuNo=73&page=1). These informed technique selection and motion. The combo branches and frame timings are game adaptations.

## Kyokushin · Karate

- **Change levels** — HP → LP → HK finishes with a high roundhouse. If the opening HP is blocked, LK → HP catches the recovery with a sweep and backfist. A blocked LP can also branch to the backfist. A landed backfist enables HK.
- **Counter** — High block → HP within 225 ms gives a backfist. Low block → HK within 270 ms gives a front kick.
- **Arrival** — HK gives the front kick. On hit follow with LP → HK for the roundhouse. [Kyokushin pack](Movesets/kyokushin.aeg)

Shane Thomas’s illustrations and terminology informed the stepping punches, backfist, guards and kicks. The Japan Karate Association’s paired drills informed mirrored height changes. The International Judo Federation’s moving-foot sweep informed the short sweep follow-up window. [Kyokushin Budo Kai, The Ultimate Beginners Guide, rev. 2.02, PDF pp. 57–58, 72, 74, 79–80 and 83–85](../../third_party_reference/21.-Kyokushin-Budo-Kai.-The-Ultimate-Beginners-Guide-author-Shane-Thomas.pdf#page=72) · [JKA, grading syllabus](https://www.jka.or.jp/en/about-jka/dan-ranking/) · [IJF, De-ashi-harai](https://judo.ijf.org/techniques/de-ashi-harai)

## Muay Thai

- **Read the inside kick** — HP → LK is a free link. Press HK after the inside kick. A hit selects a knee, a block selects a longer teep, and a miss ends the sequence. A landed knee can finish with HP for a rising elbow or HK for a teep. HP → LP → HK gives a body hook into a high round kick.
- **Counter** — High block → HP within 210 ms gives the elbow. Low check → HK within 255 ms gives the high round kick.
- **Arrival** — HK starts with the close knee. Choose the elbow or push kick on hit. [Muay Thai pack](Movesets/muay-thai.aeg)

Christoph Delp’s basic techniques and Kem’s combinations 2 and 3 informed the kick, knee and elbow rhythm. Fight Encyclopedia’s distance categories informed the distinction between the 1.55 m knee and 2.27 m teep. These distances are prototype tuning. [Muay Thai Training Exercises, PDF pp. 136–162 and 293–295](../../third_party_reference/muay-thai-training-exercises-christoph-delp-3546.pdf#page=293) · [Fight Encyclopedia, Tiip Trong](https://fightencyclopedia.com/techniques/strike/kick/front-kick/tiip-trong) · [Fight Encyclopedia, Inside Low Kick](https://fightencyclopedia.com/techniques/strike/kick/roundhouse-kick/low-kick/inside-low-kick)

## Iron Gate · Armored close combat

- **Close distance** — HP → LP → HK → LK moves from a long punch to a short punch, knee and outer reap. If the opening HP is blocked, LK gives the longer foot sweep.
- **Counter** — High block → HP within 310 ms turns the forearm into the opponent’s guard. On hit use LK for the reap. On block use HK for a knee. Low block → LK within 300 ms goes directly to the reap.
- **Arrival** — HP starts with the forearm turn and its two branches. The prototype resolves sweeps and reaps as single strike events. Paired throws would require a separate host action. [Iron Gate pack](Movesets/iron-gate.aeg)

Fiore de’i Liberi’s *Abrazare* guards and first play informed the guard-to-counter flow. Credit to Wiktenauer and the HEMA Alliance, particularly Colin Hatcher’s Getty translation, folio 6r. The modern leg actions draw on the Special Olympics games and IJF technique entries. Iron Gate combines these influences with original punches and timing. [Wiktenauer](https://wiktenauer.com/wiki/Main_Page) · [Fiore de’i Liberi, Abrazare](https://wiktenauer.com/wiki/Fiore_de%27i_Liberi) · [Special Olympics Judo Coaching Guide, 2021, PDF p. 45, games 11–14](../../third_party_reference/Judo-Coaching-Guide-Special-Olympics.pdf#page=45) · [IJF, O-soto-gari](https://judo.ijf.org/techniques/o-soto-gari) · [IJF, De-ashi-harai](https://judo.ijf.org/techniques/de-ashi-harai)

## Yang style · Tai Chi

- **Counter sequence** — Hold high guard through contact, then press LP within 345 ms for Roll Back. Two HP hits link Press and Push. HK after Push finishes with the heel kick. The low guard instead gives Push directly on HP within 310 ms.
- **Change levels** — HP → LP → HK links Parry and Punch, Punch Down and Heel Kick. A blocked opener allows LK for an outward sweep, then HP on hit.
- **Arrival** — HP launches Press. Follow with HP → HK on hit. [Tai Chi pack](Movesets/tai-chi.aeg)

The [Yang Family Traditional Hand Form](https://yangfamilytaichi.com/wp-content/uploads/2021/03/Forms-Worksheets_2020_.pdf#page=2) informed the postures. [Yang Chengfu’s Ten Essentials](https://2009.yangfamilytaichi.com/articles/the-ten-essentials-of-tai-chi-chuan/) guided weight transfer, waist rotation and how the arms follow the torso. The [Tai Chi Academy of Greater Boston form list](https://taichiboston.org/yang-style-tai-chi/) includes the lotus movement. Low Lotus adapts it to the low-kick lane. Roll Back is a single-opponent strike event and the brush is a held pose. These are original game adaptations with shortened timing. The book mentioned on CD was unavailable.

### Cloud Hands counter

After a high block, press HP within 325 ms. After a low block, press LP within 300 ms. Both start **Cloud Hands → Single Whip → Golden Rooster → Push** with HP → HK → HP on successive hits. A blocked Cloud Hands can switch to LK for Low Lotus. The earlier Roll Back and Push counters keep their original inputs. [Yang pack](Movesets/tai-chi.aeg)

Yang Chengfu’s [Methods of Applying Taiji Boxing](https://brennantranslation.wordpress.com/2011/11/24/methods-of-applying-taiji-boxing-taiji-quan-shiyong-fa/), translated by Paul Brennan, gives the rising outward hand arc, separated palm and hook, and coordinated knee and hand lift in applications 32–34 and 66–68. This game sequence skips the intervening low posture. Cloud Hands resolves as light contact. Its redirect does not steer the opponent.

## Hapkido

- **Change levels** — HP → LP → HK links inward knifehand, palm heel and a chambered side thrust. A blocked opener allows LK. A landed low turn gives HK → HP for the crescent and downward knifehand.
- **Counters** — High block → HP within 265 ms gives the downward knifehand. Low block → LP within 245 ms gives the palm heel.
- **Arrival** — HP starts with downward knifehand. On hit use LK to enter the crescent route. [Hapkido pack](Movesets/hapkido.aeg)

The Australian Hapkido Association [Student Handbook, PDF pp. 29–31](../../third_party_reference/11.-Hapkido-Student-Handbook-author-Hapkido.pdf#page=29) supplies the repertoire and circular motion principle. [Fight Encyclopedia, Standard Thrusting Side Kick](https://fightencyclopedia.com/techniques/strike/kick/side-kick/thrusting-side-kick/standard-thrusting-side-kick) informed the folded leg, support pivot and heel extension. The animation limits the pivot to keep the support ankle planted. Guards hold the endpoint.

## Jow Ga · Southern Shaolin

- **Close sequence** — LP → HP → HP → HP gives Jong Choi, Level Elbow, Level Chop and Ping Choi. HK after Ping Choi adds a snap kick. On a blocked opening Kwa Choi use LK → HP for the low side kick into Kup Choi.
- **Counters** — High block → LP within 260 ms enters at Level Elbow. Low block → HP within 220 ms gives the covering palm and backfist.
- **Arrival** — HP enters at Level Elbow. [Jow Ga pack](Movesets/jow-ga.aeg)

Ronald Wheeler’s [The Power of Shaolin Kung Fu, PDF pp. 63–69, 94–98, 118 and 167](../../third_party_reference/the-power-of-shaolin-kung-fu-ronald-wheeler-3543.pdf#page=63) informed the supporting hand on Kwa Choi, downward Kup Choi and short Jong Choi. The elbow, chop and straight finish adapt movement 23 on PDF p. 98 to a single equipped lead.

## Standing MMA

- **Read the kick** — HP → LP → LK gives jab, rib hook and outer thigh kick. Buffer HK after LK. A hit selects Head Round, a block selects the shorter Probe Kick, and a miss gives no follow-up. A landed Head Round links to LP. Probe Kick links to HP for Overhand.
- **Counters** — High block → HP within 220 ms gives Overhand. Low block → HP within 250 ms gives Uppercut.
- **Arrival** — LP gives Uppercut, then HP returns to the jab. [Standing MMA pack](Movesets/mma.aeg)

Danny Plyler and Chad Seibert’s [The Ultimate Mixed Martial Arts Training Guide, PDF pp. 125–143](../../third_party_reference/the-ultimate-mixed-martial-arts-training-guide-danny-plyler-chad-seibert-3547.pdf#page=125) informed the hook arc, overhand, elbow cover and low-to-high round kick change. Rear attacks move to the equipped side and the low shell is an original defensive pose.

## Turning Gate · Aikido and judo

- **Entries** — HP → LP → HK links Shomen, Chudan Tsuki and Knee Wheel. A blocked opener gives LK for Small Reap. Another LK on hit opens the arc into Large Reap. A blocked LP allows LK for Ankle Prop.
- **Counters** — High block → LP within 310 ms gives Turning Draw. HK on hit gives Knee Wheel. LK on block gives Ankle Prop. Low block → LK within 290 ms gives Small Reap.
- **Arrival** — LP starts with Turning Draw. [Turning Gate pack](Movesets/turning-gate.aeg)

This is an Aetherguard hybrid. The hand lanes draw from [Aikido by the Bay, A Beginner’s Guide to Aikido, PDF pp. 31–35, 42 and 50–51](../../third_party_reference/A-beginner-s-guide-to-aikido-Aikido-by-the-Bay.pdf#page=31) and [Aikikai Ireland’s sixth kyu exercises](https://www.aikikaiireland.ie/Downloads/6KYU_Detail.pdf#page=1). Turning Draw shortens the tenkan to an upper-body turn with both palms rising. The raised guard holds the top of the two-hand exercise. The low receive is a game pose.

The leg lanes adapt the International Judo Federation’s [Hiza-guruma](https://judo.ijf.org/techniques/hiza-guruma), [Sasae-tsurikomi-ashi](https://judo.ijf.org/techniques/sasae-tsurikomi-ashi), [Ko-uchi-gari](https://judo.ijf.org/techniques/ko-uchi-gari) and [O-uchi-gari](https://judo.ijf.org/techniques/o-uchi-gari). The clips distinguish knee and ankle height, lifting and drawing hands, and the direction of each reap. Like the [Special Olympics Judo Coaching Guide’s movement drills, PDF p. 45](../../third_party_reference/Judo-Coaching-Guide-Special-Olympics.pdf#page=45), these isolate the leg action. The [optional reaction pack](Movesets/turning-gate-pairs.aeg) adds a short stumble on Small Reap and a backward breakfall on Large Reap. The latter draws on [British Judo’s 1st Sho syllabus, PDF p. 6](https://www.britishjudo.org.uk/wp-content/uploads/2024/10/JudoKids-1st-Sho-Syllabus.pdf#page=6). A confirmed hit, suitable grounded human target, alignment, gap of 0.53–0.88 m and rear clearance are required. Otherwise the strike resolves alone. These clips do not force grips, relocate the target or implement joint locks.

## Reference and integration notes

[Fight Encyclopedia](https://fightencyclopedia.com/) provided the technique taxonomy. PDF links point into the local [third-party reference library](../../third_party_reference/). Page numbers count from the first PDF page. The packs contain original data and animation cue names. Their runtime dependencies are the combat core and the base pack. See the [host and add-on guide](README.md) for contact events, selection and testing.
