#include "menu/touch_texts.hpp"

#include "menu/page_words.hpp"

namespace vexxed {
namespace {

struct TouchWords {
  std::string_view file; // the end of its name
  int number;
  Words words; // <3> and so on: the pictures of the moves, see ActionInText. <8> is an arrow
};
// The names of the moves are those of the discs. Every <pause> starts a new page: one step on each, in at most three lines.
constexpr TouchWords kTexts[] = {
    // The training level
    {"addendum.txm", 77,
     {"You play with both thumbs. The left half of the screen is for walking."
      "<pause>Put your left thumb down anywhere there. The stick <7> appears under it."
      "<pause>Slide the thumb the way you want to go. Slide farther to run, lift it to stop."
      "<pause>Slide your right thumb over the right half to look around."
      "<pause>Now walk to the end of the walkway in front of you.",
      "Tu joues avec les deux pouces. La moiti&eacute; gauche de l'&eacute;cran sert &agrave; marcher."
      "<pause>Pose le pouce gauche o&ugrave; tu veux dans cette moiti&eacute;. Le stick <7> appara&icirc;t dessous."
      "<pause>Glisse le pouce vers l'endroit voulu. Plus loin pour courir, l&egrave;ve-le pour t'arr&ecirc;ter."
      "<pause>Glisse le pouce droit sur la moiti&eacute; droite pour regarder autour de toi."
      "<pause>Va maintenant au bout de la passerelle devant toi.",
      "Du spielst mit beiden Daumen. Die linke H&auml;lfte des Bildschirms ist zum Laufen da."
      "<pause>Lege dort den linken Daumen auf, egal wo. Der Stick <7> erscheint darunter."
      "<pause>Schiebe den Daumen dorthin, wo du hinwillst. Weiter: rennen. Loslassen: stehen."
      "<pause>Schiebe den rechten Daumen &uuml;ber die rechte H&auml;lfte, um dich umzusehen."
      "<pause>Lauf jetzt bis zum Ende des Stegs vor dir.",
      "Se juega con los dos pulgares. La mitad izquierda de la pantalla es para caminar."
      "<pause>Pon ah&iacute; el pulgar izquierdo, donde quieras. El stick <7> aparece debajo."
      "<pause>Desl&iacute;zalo hacia donde quieras ir. M&aacute;s lejos para correr, lev&aacute;ntalo para parar."
      "<pause>Desliza el pulgar derecho por la mitad derecha para mirar alrededor."
      "<pause>Ahora camina hasta el final de la pasarela que tienes delante.",
      "Si gioca con tutti e due i pollici. La met&agrave; sinistra dello schermo serve per camminare."
      "<pause>Metti l&igrave; il pollice sinistro, dove vuoi. Lo stick <7> appare sotto."
      "<pause>Fallo scorrere dove vuoi andare. Pi&ugrave; lontano per correre, alzalo per fermarti."
      "<pause>Fai scorrere il pollice destro sulla met&agrave; destra per guardarti intorno."
      "<pause>Ora cammina fino in fondo alla passerella davanti a te."}},
    {"addendum.txm", 88,
     {"Excellent. To JUMP, tap <3> with your right thumb.",
      "Excellent. Pour SAUTER, touche <3> avec le pouce droit.",
      "Ausgezeichnet. Tippe zum SPRINGEN mit dem rechten Daumen auf <3>.",
      "Excelente. Para SALTAR, toca <3> con el pulgar derecho.",
      "Eccellente. Per SALTARE, tocca <3> con il pollice destro."}},
    {"addendum.txm", 89,
     {"Excellent. The buttons for your right thumb are at the right edge."
      "<pause>Their pictures show what Vexx can do right now, and change as he moves."
      "<pause>This one is JUMP: <3>. Tap it and Vexx jumps."
      "<pause>To cross a gap, keep your left thumb pushed towards the other side and tap <3>."
      "<pause>Try jumping across this gap.",
      "Excellent. Les boutons du pouce droit sont au bord droit de l'&eacute;cran."
      "<pause>Leurs images montrent ce que Vexx peut faire, et changent avec ses mouvements."
      "<pause>Celui-ci sert &agrave; SAUTER : <3>. Touche-le et Vexx saute."
      "<pause>Pour passer un trou, garde le pouce gauche vers l'autre c&ocirc;t&eacute; et touche <3>."
      "<pause>Essaie de sauter par-dessus ce trou.",
      "Ausgezeichnet. Die Tasten f&uuml;r den rechten Daumen sind am rechten Rand."
      "<pause>Ihre Bilder zeigen, was Vexx gerade tun kann, und &auml;ndern sich mit ihm."
      "<pause>Das ist der SPRUNG: <3>. Tippe darauf, und Vexx springt."
      "<pause>Halte f&uuml;r eine Spalte den linken Daumen zur anderen Seite und tippe auf <3>."
      "<pause>Spring jetzt &uuml;ber diese Spalte.",
      "Excelente. Los botones del pulgar derecho est&aacute;n en el borde derecho."
      "<pause>Sus dibujos muestran lo que Vexx puede hacer ahora, y cambian con &eacute;l."
      "<pause>Este es para SALTAR: <3>. T&oacute;calo y Vexx salta."
      "<pause>Para cruzar un hueco, mant&eacute;n el pulgar izquierdo hacia el otro lado y toca <3>."
      "<pause>Intenta saltar este hueco.",
      "Eccellente. I pulsanti per il pollice destro sono sul bordo destro."
      "<pause>Le figure mostrano cosa pu&ograve; fare Vexx ora, e cambiano con lui."
      "<pause>Questo serve per SALTARE: <3>. Toccalo e Vexx salta."
      "<pause>Per superare un vuoto, tieni il pollice sinistro verso l'altro lato e tocca <3>."
      "<pause>Prova a saltare questo vuoto."}},
    {"addendum.txm", 100,
     {"This gap is too wide for a normal JUMP. You need the LONG JUMP."
      "<pause>For it, your right thumb slides from one button to another without lifting."
      "<pause>1. Run towards the gap with your left thumb: <7>"
      "<pause>2. While running, press <9> with your right thumb and keep it down."
      "<pause>3. Slide that thumb up to <3>. Vexx leaps as soon as it gets there."
      "<pause>It is one quick stroke: <9> <8> <3> The light on the buttons shows you the way.",
      "Ce trou est trop large pour un SAUT normal. Il te faut le LONG SAUT."
      "<pause>Pour cela, le pouce droit glisse d'un bouton &agrave; l'autre sans se lever."
      "<pause>1. Cours vers le trou avec le pouce gauche : <7>"
      "<pause>2. En courant, appuie sur <9> avec le pouce droit et ne le l&egrave;ve pas."
      "<pause>3. Glisse ce pouce jusqu'&agrave; <3>. Vexx bondit d&egrave;s qu'il y arrive."
      "<pause>C'est un seul geste rapide : <9> <8> <3> La lumi&egrave;re te montre le chemin.",
      "Diese Spalte ist zu breit f&uuml;r einen normalen Sprung. Hier hilft der WEITSPRUNG."
      "<pause>Daf&uuml;r gleitet der rechte Daumen von einer Taste zur anderen, ohne sich zu heben."
      "<pause>1. Renne mit dem linken Daumen auf die Spalte zu: <7>"
      "<pause>2. Dr&uuml;cke im Laufen mit dem rechten Daumen auf <9> und lass ihn unten."
      "<pause>3. Schiebe ihn hoch zu <3>. Sobald er dort ist, springt Vexx."
      "<pause>Es ist ein einziger schneller Zug: <9> <8> <3> Das Licht zeigt dir den Weg.",
      "Este hueco es demasiado ancho para un SALTO normal. Usa el SALTO LARGO."
      "<pause>Para eso, el pulgar derecho se desliza de un bot&oacute;n a otro sin levantarse."
      "<pause>1. Corre hacia el hueco con el pulgar izquierdo: <7>"
      "<pause>2. Mientras corres, pulsa <9> con el pulgar derecho y no lo levantes."
      "<pause>3. Desl&iacute;zalo hasta <3>. Vexx salta en cuanto llega."
      "<pause>Es un solo gesto r&aacute;pido: <9> <8> <3> La luz te muestra el camino.",
      "Questo vuoto &egrave; troppo ampio per un SALTO normale. Serve il SALTO LUNGO."
      "<pause>Il pollice destro scorre da un pulsante all'altro senza alzarsi."
      "<pause>1. Corri verso il vuoto con il pollice sinistro: <7>"
      "<pause>2. Mentre corri, premi <9> con il pollice destro e non alzarlo."
      "<pause>3. Fallo scorrere fino a <3>. Vexx salta appena ci arriva."
      "<pause>&Egrave; un solo gesto veloce: <9> <8> <3> La luce ti mostra la strada."}},
    {"addendum.txm", 102,
     {"To get higher than with a normal JUMP, use the PULSE JUMP."
      "<pause>Again your right thumb slides from one button to another without lifting."
      "<pause>1. Stand still: lift your left thumb."
      "<pause>2. Press <9> with your right thumb and keep it down. Vexx crouches."
      "<pause>3. Slide that thumb up to <3>. Vexx shoots up into the air."
      "<pause>In one stroke: <9> <8> <3> Try it to get on top of this structure.",
      "Pour monter plus haut qu'avec un SAUT normal, utilise le SAUT AVEC IMPULSION."
      "<pause>Le pouce droit glisse encore d'un bouton &agrave; l'autre sans se lever."
      "<pause>1. Arr&ecirc;te-toi : l&egrave;ve le pouce gauche."
      "<pause>2. Appuie sur <9> avec le pouce droit sans le lever. Vexx s'accroupit."
      "<pause>3. Glisse ce pouce jusqu'&agrave; <3>. Vexx s'&eacute;lance dans les airs."
      "<pause>En un geste : <9> <8> <3> Essaie de monter ainsi sur cette structure.",
      "H&ouml;her als mit einem normalen Sprung kommst du mit dem PULS-SPRUNG."
      "<pause>Wieder gleitet der rechte Daumen von einer Taste zur anderen, ohne sich zu heben."
      "<pause>1. Bleib stehen: Hebe den linken Daumen."
      "<pause>2. Dr&uuml;cke mit dem rechten Daumen auf <9> und lass ihn unten. Vexx duckt sich."
      "<pause>3. Schiebe ihn hoch zu <3>. Vexx schie&szlig;t in die Luft."
      "<pause>In einem Zug: <9> <8> <3> Spring so auf dieses Bauwerk.",
      "Para llegar m&aacute;s alto que con un SALTO normal, usa el SALTO CON IMPULSO."
      "<pause>El pulgar derecho se desliza otra vez de un bot&oacute;n a otro sin levantarse."
      "<pause>1. No te muevas: levanta el pulgar izquierdo."
      "<pause>2. Pulsa <9> con el pulgar derecho y no lo levantes. Vexx se agacha."
      "<pause>3. Desl&iacute;zalo hasta <3>. Vexx sale disparado hacia arriba."
      "<pause>En un gesto: <9> <8> <3> Intenta subir as&iacute; a esta estructura.",
      "Per salire pi&ugrave; in alto di un SALTO normale, usa il SALTO POTENZIATO."
      "<pause>Il pollice destro scorre di nuovo da un pulsante all'altro senza alzarsi."
      "<pause>1. Resta fermo: alza il pollice sinistro."
      "<pause>2. Premi <9> con il pollice destro e non alzarlo. Vexx si accovaccia."
      "<pause>3. Fallo scorrere fino a <3>. Vexx schizza in aria."
      "<pause>In un gesto: <9> <8> <3> Prova a salire cos&igrave; su questa struttura."}},
    {"addendum.txm", 108,
     {"In the water, the big button turns into SWIM: <4>"
      "<pause>Underwater, keep your right thumb on <4> to SWIM, and steer with <7>."
      "<pause>On the surface, steer with <7> and tap <4> again and again to move forward."
      "<pause>Try swimming to the door at the bottom of this pool.",
      "Dans l'eau, le grand bouton sert &agrave; NAGER : <4>"
      "<pause>Sous l'eau, garde le pouce droit sur <4> pour NAGER et dirige-toi avec <7>."
      "<pause>&Agrave; la surface, dirige-toi avec <7> et touche <4> plusieurs fois pour avancer."
      "<pause>Essaie de nager jusqu'&agrave; la porte au fond de ce bassin.",
      "Im Wasser wird die gro&szlig;e Taste zum SCHWIMMEN: <4>"
      "<pause>Lass unter Wasser den rechten Daumen auf <4>, um zu SCHWIMMEN. Lenke mit <7>."
      "<pause>Lenke an der Oberfl&auml;che mit <7> und tippe immer wieder auf <4>."
      "<pause>Schwimm jetzt zur T&uuml;r am Grund dieses Beckens.",
      "En el agua, el bot&oacute;n grande sirve para NADAR: <4>"
      "<pause>Bajo el agua, deja el pulgar derecho en <4> para NADAR y gu&iacute;ate con <7>."
      "<pause>En la superficie, gu&iacute;ate con <7> y toca <4> una y otra vez para avanzar."
      "<pause>Intenta nadar hasta la puerta del fondo de esta piscina.",
      "Nell'acqua, il pulsante grande serve per NUOTARE: <4>"
      "<pause>Sott'acqua, tieni il pollice destro su <4> per NUOTARE e guida con <7>."
      "<pause>In superficie, guida con <7> e tocca <4> pi&ugrave; volte per avanzare."
      "<pause>Prova a nuotare fino alla porta in fondo a questa vasca."}},
    {"addendum.txm", 109,
     {"The War Talons allow you to CLIMB walls like the one in front of you."
      "<pause>JUMP onto the wall. Then slide your left thumb the way you want to climb: <7>"
      "<pause>To leap up, down, left or right, hold <7> that way and tap <3>."
      "<pause>To jump off the wall, lift your left thumb and tap <3>.",
      "Les Gantelets Griffus te permettent d'ESCALADER des murs comme celui-ci."
      "<pause>SAUTE sur le mur. Puis glisse le pouce gauche vers l'endroit voulu : <7>"
      "<pause>Pour bondir dans une direction, garde <7> de ce c&ocirc;t&eacute; et touche <3>."
      "<pause>Pour quitter le mur, l&egrave;ve le pouce gauche et touche <3>.",
      "Mit den Kriegskrallen kannst du W&auml;nde wie die vor dir HOCHKLETTERN."
      "<pause>SPRING an die Wand. Schiebe dann den linken Daumen dorthin, wo du hinwillst: <7>"
      "<pause>F&uuml;r einen Satz in eine Richtung halte <7> dorthin und tippe auf <3>."
      "<pause>Um von der Wand wegzuspringen, hebe den linken Daumen und tippe auf <3>.",
      "Las Garras de Guerra te permiten ESCALAR paredes como la que tienes delante."
      "<pause>SALTA a la pared. Luego desliza el pulgar izquierdo hacia donde quieras ir: <7>"
      "<pause>Para brincar en una direcci&oacute;n, mant&eacute;n <7> hacia ese lado y toca <3>."
      "<pause>Para saltar fuera de la pared, levanta el pulgar izquierdo y toca <3>.",
      "I War Talon ti permettono di SCALARE pareti come quella davanti a te."
      "<pause>SALTA sulla parete. Poi fai scorrere il pollice sinistro dove vuoi andare: <7>"
      "<pause>Per balzare in una direzione, tieni <7> da quella parte e tocca <3>."
      "<pause>Per staccarti dalla parete, alza il pollice sinistro e tocca <3>."}},
    {"addendum.txm", 137,
     {"Now for combat. The big button at the right is your ATTACK: <4>"
      "<pause>Tap it three times in a row to do a 3-Hit Slash Combo: <4>, <4>, <4>",
      "Passons au combat. Le grand bouton &agrave; droite sert &agrave; ATTAQUER : <4>"
      "<pause>Touche-le trois fois de suite pour encha&icirc;ner 3 coups : <4>, <4>, <4>",
      "Jetzt zum Kampf. Die gro&szlig;e Taste rechts ist dein ANGRIFF: <4>"
      "<pause>Tippe dreimal schnell darauf f&uuml;r eine Kombo aus 3 Hieben: <4>, <4>, <4>",
      "Ahora, el combate. El bot&oacute;n grande de la derecha es para ATACAR: <4>"
      "<pause>T&oacute;calo tres veces seguidas para un combo de 3 zarpazos: <4>, <4>, <4>",
      "Ora il combattimento. Il pulsante grande a destra serve per ATTACCARE: <4>"
      "<pause>Toccalo tre volte di fila per una combo di 3 colpi: <4>, <4>, <4>"}},
    {"addendum.txm", 138,
     {"Good. The UPPERCUT is a slide too, this time to the big button."
      "<pause>1. Press <9> with your right thumb and keep it down."
      "<pause>2. Slide that thumb to <4> without lifting it."
      "<pause>In one stroke: <9> <8> <4> Use it against airborne enemies.",
      "Bien jou&eacute;. L'UPPERCUT se fait aussi en glissant, vers le grand bouton."
      "<pause>1. Appuie sur <9> avec le pouce droit et ne le l&egrave;ve pas."
      "<pause>2. Glisse ce pouce jusqu'&agrave; <4> sans le lever."
      "<pause>En un geste : <9> <8> <4> Utilise-le contre les ennemis volants.",
      "Gut. Auch beim AUFW&Auml;RTSHAKEN gleitet der Daumen, diesmal zur gro&szlig;en Taste."
      "<pause>1. Dr&uuml;cke mit dem rechten Daumen auf <9> und lass ihn unten."
      "<pause>2. Schiebe ihn zu <4>, ohne ihn zu heben."
      "<pause>In einem Zug: <9> <8> <4> Er hilft gegen Gegner in der Luft.",
      "Bien. El GANCHO tambi&eacute;n se hace deslizando, ahora hacia el bot&oacute;n grande."
      "<pause>1. Pulsa <9> con el pulgar derecho y no lo levantes."
      "<pause>2. Desl&iacute;zalo hasta <4> sin levantarlo."
      "<pause>En un gesto: <9> <8> <4> &Uacute;salo contra enemigos en el aire.",
      "Bene. Anche l'UPPERCUT si fa scorrendo, questa volta verso il pulsante grande."
      "<pause>1. Premi <9> con il pollice destro e non alzarlo."
      "<pause>2. Fallo scorrere fino a <4> senza alzarlo."
      "<pause>In un gesto: <9> <8> <4> Usalo contro i nemici volanti."}},
    {"addendum.txm", 139,
     {"The GROUNDBLAST needs two taps, not a slide."
      "<pause>1. Tap <3> to JUMP into the air."
      "<pause>2. While Vexx is in the air, tap <9>. He smashes into the ground.",
      "Le TREMBLEMENT DE TERRE se fait en deux touches, sans glisser."
      "<pause>1. Touche <3> pour SAUTER."
      "<pause>2. Pendant que Vexx est en l'air, touche <9>. Il s'&eacute;crase au sol.",
      "F&uuml;r die BODENEXPLOSION tippst du zweimal, ohne zu schieben."
      "<pause>1. Tippe auf <3>, um in die Luft zu SPRINGEN."
      "<pause>2. Tippe auf <9>, w&auml;hrend Vexx in der Luft ist. Er kracht auf den Boden.",
      "La EXPLOSI&Oacute;N DE TERRENO son dos toques, sin deslizar."
      "<pause>1. Toca <3> para SALTAR."
      "<pause>2. Mientras Vexx est&aacute; en el aire, toca <9>. Se estrella contra el suelo.",
      "Il COLPO A TERRA si fa con due tocchi, senza scorrere."
      "<pause>1. Tocca <3> per SALTARE."
      "<pause>2. Mentre Vexx &egrave; in aria, tocca <9>. Si schianta a terra."}},
    {"addendum.txm", 140,
     {"In the air, the big button turns into the FLARE KICK."
      "<pause>Tap <3> to JUMP, and then tap <4> while Vexx is in the air.",
      "En l'air, le grand bouton sert &agrave; donner un COUP DE PIED."
      "<pause>Touche <3> pour SAUTER, puis touche <4> pendant que Vexx est en l'air.",
      "In der Luft wird die gro&szlig;e Taste zum TRITT."
      "<pause>Tippe auf <3>, um zu SPRINGEN, und dann auf <4>, w&auml;hrend Vexx in der Luft ist.",
      "En el aire, el bot&oacute;n grande sirve para dar una PATADA."
      "<pause>Toca <3> para SALTAR y luego toca <4> mientras Vexx est&aacute; en el aire.",
      "In aria, il pulsante grande serve per dare un CALCIO."
      "<pause>Tocca <3> per SALTARE, poi tocca <4> mentre Vexx &egrave; in aria."}},
    {"addendum.txm", 152,
     {"To look around, slide your right thumb over the right half of the screen: <11>"
      "<pause>Try pointing the center of the view towards each of the 6 SOUL JARS around you.",
      "Pour regarder autour de toi, glisse le pouce droit sur la moiti&eacute; droite : <11>"
      "<pause>Essaie de mettre chacune des 6 JARRES au centre de l'image.",
      "Um dich umzusehen, schiebe den rechten Daumen &uuml;ber die rechte H&auml;lfte: <11>"
      "<pause>Richte die Mitte des Bildes auf jeden der 6 SEELENKR&Uuml;GE um dich herum.",
      "Para mirar alrededor, desliza el pulgar derecho por la mitad derecha: <11>"
      "<pause>Intenta poner cada una de las 6 VASIJAS en el centro de la imagen.",
      "Per guardarti intorno, fai scorrere il pollice destro sulla met&agrave; destra: <11>"
      "<pause>Prova a mettere ognuna delle 6 GIARE al centro dell'immagine."}},
    // The first world
    {"addendum.txm", 165,
     {"To turn the camera around Vexx, slide your right thumb over the right half: <11>"
      "<pause>Start on a free spot, not on a button.",
      "Pour tourner la cam&eacute;ra autour de Vexx, glisse le pouce droit sur la moiti&eacute; droite : <11>"
      "<pause>Commence &agrave; un endroit libre, pas sur un bouton.",
      "Um die Kamera um Vexx zu drehen, schiebe den rechten Daumen &uuml;ber die rechte H&auml;lfte: <11>"
      "<pause>Fang an einer freien Stelle an, nicht auf einer Taste.",
      "Para girar la c&aacute;mara alrededor de Vexx, desliza el pulgar derecho por la mitad derecha: <11>"
      "<pause>Empieza en un lugar libre, no sobre un bot&oacute;n.",
      "Per girare la telecamera intorno a Vexx, fai scorrere il pollice destro sulla met&agrave; destra: <11>"
      "<pause>Inizia da un punto libero, non da un pulsante."}},
    {"addendum.txm", 166,
     {"To view your WRAITHHEART clues, tap PAUSE at the top of the screen."
      "<pause>Then tap INVENTORY.",
      "Pour voir tes indices sur les COEURS, touche PAUSE en haut de l'&eacute;cran."
      "<pause>Touche ensuite INVENTAIRE.",
      "Um deine Hinweise zu den HERZEN zu sehen, tippe oben auf PAUSE."
      "<pause>Tippe dann auf INVENTAR.",
      "Para ver tus pistas de los CORAZONES, toca PAUSA en la parte superior."
      "<pause>Luego toca INVENTARIO.",
      "Per vedere gli indizi sui CUORI, tocca PAUSA in alto sullo schermo."
      "<pause>Poi tocca INVENTARIO."}},
    {"addendum.txm", 167,
     {"Perform a PULSE JUMP to gain extra height."
      "<pause>Stand still. Press <9> with your right thumb and keep it down."
      "<pause>Slide it up to <3> without lifting it: <9> <8> <3>",
      "Le SAUT AVEC IMPULSION te porte plus haut."
      "<pause>Arr&ecirc;te-toi. Appuie sur <9> avec le pouce droit et ne le l&egrave;ve pas."
      "<pause>Glisse-le jusqu'&agrave; <3> sans le lever : <9> <8> <3>",
      "Mit dem PULS-SPRUNG kommst du h&ouml;her."
      "<pause>Bleib stehen. Dr&uuml;cke mit dem rechten Daumen auf <9> und lass ihn unten."
      "<pause>Schiebe ihn hoch zu <3>, ohne ihn zu heben: <9> <8> <3>",
      "El SALTO CON IMPULSO te lleva m&aacute;s alto."
      "<pause>No te muevas. Pulsa <9> con el pulgar derecho y no lo levantes."
      "<pause>Desl&iacute;zalo hasta <3> sin levantarlo: <9> <8> <3>",
      "Il SALTO POTENZIATO ti porta pi&ugrave; in alto."
      "<pause>Resta fermo. Premi <9> con il pollice destro e non alzarlo."
      "<pause>Fallo scorrere fino a <3> senza alzarlo: <9> <8> <3>"}},
    {"addendum.txm", 168,
     {"Perform an UPPERCUT ATTACK to send enemies into the air."
      "<pause>Stand still. Press <9> with your right thumb and keep it down."
      "<pause>Slide it to <4> without lifting it: <9> <8> <4>",
      "L'UPPERCUT envoie les ennemis en l'air."
      "<pause>Arr&ecirc;te-toi. Appuie sur <9> avec le pouce droit et ne le l&egrave;ve pas."
      "<pause>Glisse-le jusqu'&agrave; <4> sans le lever : <9> <8> <4>",
      "Der AUFW&Auml;RTSHAKEN schleudert Gegner in die Luft."
      "<pause>Bleib stehen. Dr&uuml;cke mit dem rechten Daumen auf <9> und lass ihn unten."
      "<pause>Schiebe ihn zu <4>, ohne ihn zu heben: <9> <8> <4>",
      "El GANCHO lanza a los enemigos por el aire."
      "<pause>No te muevas. Pulsa <9> con el pulgar derecho y no lo levantes."
      "<pause>Desl&iacute;zalo hasta <4> sin levantarlo: <9> <8> <4>",
      "L'UPPERCUT lancia in aria i nemici."
      "<pause>Resta fermo. Premi <9> con il pollice destro e non alzarlo."
      "<pause>Fallo scorrere fino a <4> senza alzarlo: <9> <8> <4>"}},
    {"addendum.txm", 169,
     {"Perform a LONG JUMP to gain extra distance."
      "<pause>While running, press <9> with your right thumb and keep it down."
      "<pause>Slide it to <3> at once, without lifting it: <9> <8> <3>",
      "Le LONG SAUT te porte plus loin."
      "<pause>En courant, appuie sur <9> avec le pouce droit et ne le l&egrave;ve pas."
      "<pause>Glisse-le aussit&ocirc;t jusqu'&agrave; <3> sans le lever : <9> <8> <3>",
      "Mit dem WEITSPRUNG kommst du weiter."
      "<pause>Dr&uuml;cke im Laufen mit dem rechten Daumen auf <9> und lass ihn unten."
      "<pause>Schiebe ihn sofort zu <3>, ohne ihn zu heben: <9> <8> <3>",
      "El SALTO LARGO te lleva m&aacute;s lejos."
      "<pause>Mientras corres, pulsa <9> con el pulgar derecho y no lo levantes."
      "<pause>Desl&iacute;zalo enseguida hasta <3> sin levantarlo: <9> <8> <3>",
      "Il SALTO LUNGO ti porta pi&ugrave; lontano."
      "<pause>Mentre corri, premi <9> con il pollice destro e non alzarlo."
      "<pause>Fallo scorrere subito fino a <3> senza alzarlo: <9> <8> <3>"}},
    {"addendum.txm", 170,
     {"CLIMBING WALLS are engraved with unique markings. JUMP onto one to start climbing."
      "<pause>Slide your left thumb the way you want to climb: <7>"
      "<pause>To climb faster, hold <7> up and press <3>. Lift that thumb to grab the wall again."
      "<pause>To jump away from the wall, lift your left thumb and tap <3>."
      "<pause>To let go of the wall, tap <4>.",
      "Des marques sp&eacute;ciales sont grav&eacute;es sur les MURS D'ESCALADE. SAUTE dessus pour grimper."
      "<pause>Glisse le pouce gauche vers l'endroit voulu : <7>"
      "<pause>Pour aller plus vite, garde <7> vers le haut et appuie sur <3>. L&acirc;che-le pour t'agripper."
      "<pause>Pour sauter loin du mur, l&egrave;ve le pouce gauche et touche <3>."
      "<pause>Pour l&acirc;cher le mur, touche <4>.",
      "In KLETTERW&Auml;NDE sind Zeichen eingraviert. SPRING an eine, um zu klettern."
      "<pause>Schiebe den linken Daumen dorthin, wo du hinwillst: <7>"
      "<pause>Schneller geht es, wenn du <7> nach oben h&auml;ltst und <3> dr&uuml;ckst. Lass <3> los, um dich festzuhalten."
      "<pause>Um von der Wand wegzuspringen, hebe den linken Daumen und tippe auf <3>."
      "<pause>Um die Wand loszulassen, tippe auf <4>.",
      "Las PAREDES DE ESCALADA tienen se&ntilde;ales grabadas. SALTA a una para escalar."
      "<pause>Desliza el pulgar izquierdo hacia donde quieras ir: <7>"
      "<pause>Para ir m&aacute;s r&aacute;pido, mant&eacute;n <7> hacia arriba y pulsa <3>. Su&eacute;ltalo para agarrarte."
      "<pause>Para saltar lejos de la pared, levanta el pulgar izquierdo y toca <3>."
      "<pause>Para soltarte de la pared, toca <4>.",
      "Le MURA SCALABILI hanno incisioni particolari. SALTA su una per arrampicarti."
      "<pause>Fai scorrere il pollice sinistro dove vuoi andare: <7>"
      "<pause>Per salire pi&ugrave; in fretta, tieni <7> in alto e premi <3>. Lascialo per aggrapparti."
      "<pause>Per saltare via dal muro, alza il pollice sinistro e tocca <3>."
      "<pause>Per lasciare il muro, tocca <4>."}},
    {"world6.txm", 2,
     {"Hold <10> to increase your travel speed.", "Maintiens <10> pour aller plus vite.", "Halte <10>, um schneller zu werden.", "Mant&eacute;n <10> para ir m&aacute;s r&aacute;pido.",
      "Tieni premuto <10> per andare pi&ugrave; veloce."}},
    // The Xbox says "Press A" here.
    {"memoryunit.txm", 11,
     {"Unable to load game.\\n\\nTap to continue.", "Impossible de charger la partie.\\n\\nTouche pour continuer.", "Das Spiel kann nicht geladen werden.\\n\\nTippe, um fortzufahren.",
      "No se puede cargar la partida.\\n\\nToca para continuar.", "Impossibile caricare la partita.\\n\\nTocca per continuare."}},
    {"memoryunit.txm", 13,
     {"Unable to load options.\\n\\nTap to continue.", "Impossible de charger les options.\\n\\nTouche pour continuer.", "Die Optionen k&ouml;nnen nicht geladen werden.\\n\\nTippe, um fortzufahren.",
      "No se pueden cargar las opciones.\\n\\nToca para continuar.", "Impossibile caricare le opzioni.\\n\\nTocca per continuare."}},
};

} // namespace

std::string TouchText(std::string_view file, int number, int language) {
  for (const TouchWords& text : kTexts)
    if (text.number == number && file.ends_with(text.file))
      return Pick(text.words, language);
  return {};
}

std::string ShortTouchText(const std::string& text) {
  constexpr std::string_view kPage = "<pause>";
  const std::size_t last = text.rfind(kPage);
  const std::size_t before = last == std::string::npos || last == 0 ? std::string::npos : text.rfind(kPage, last - 1);
  return before == std::string::npos ? text : text.substr(before + kPage.size());
}

std::string TapToStart(int language) {
  return Pick({"Tap to start", "Touche pour commencer", "Tippe zum Starten", "Toca para empezar", "Tocca per iniziare"}, language);
}

std::optional<TouchButton> SlideIn(std::string_view file, int number) {
  if (!file.ends_with("addendum.txm"))
    return std::nullopt;
  switch (number) {
  case 100: case 102: case 167: case 169: return TouchButton::Jump;
  case 138: case 168: return TouchButton::Attack;
  default: return std::nullopt;
  }
}

} // namespace vexxed
