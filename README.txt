KSM's idle control 1.0.0  -  Euro Truck Simulator 2
===================================================

(English below)


NEDERLANDS
----------

Wat het doet
  Stilstaand het toerental instellen met je cruisecontrol-knoppen, zoals de
  toerenregeling op een echte truck.

Zo gebruik je het
  Zet de motor aan, sta stil met de versnelling in neutraal.
  Cruise +         toerental omhoog in stappen van 50; vasthouden loopt door.
  Cruise -         toerental omlaag; terug op stationair is de regeling uit.
  Cruise aan/uit   regeling uit.
  Rem, koppeling, een versnelling kiezen, wegrijden of de motor uit: direct uit.
  Het gaspedaal blijft gewoon werken.

Knoppen
  De plugin volgt automatisch wat je in de game hebt ingesteld bij cruisecontrol
  verhogen, verlagen en aan/uit: stuurwiel, button box, toetsenbord, muis of
  gamepad, ook combinaties zoals Shift + pijltje. Niets ingesteld? Doe dat in
  de game bij Opties > Toetsen en knoppen. Wijzigingen worden vanzelf opgepikt.

Installeren
  1. Sluit de game.
  2. Start KSM_Idle_Control_Setup.exe en klik op Installeren.
     Toont Windows "Uw pc is beschermd"? Klik op "Meer informatie" en dan op
     "Toch uitvoeren". (Of: rechtsklik het bestand > Eigenschappen >
     Blokkering opheffen.) Dat komt doordat het programma niet digitaal
     ondertekend is.
  3. Start de game. Vraagt de game of de plugin (SDK) mag laden, kies OK.

Instellingen (hoeft niet)
  Druk op Windows + R, typ  %APPDATA%\KSMIdleControl  en open settings.ini
  (het bestand ontstaat na de eerste keer dat je de game start).
    step=50          toeren per druk
    max_rpm=2000     hoogste instelbare toerental
    ramp=50          hoe snel het toerental meeloopt (toeren per seconde)
    repeat_ms=1000   tijd tussen de stappen als je de knop vasthoudt
  Opslaan is genoeg; het werkt binnen 2 seconden, ook terwijl de game draait.

Goed om te weten
  - Kiest je (automatische) versnellingsbak zelf een versnelling zodra het
    toerental oploopt, dan stopt de regeling en blijft ze uit tot je de motor
    opnieuw start.
  - Gemaakt en getest met ETS2 1.62. De plugin gebruikt alleen de officiele
    SCS SDK en past niets aan in de game.
  - Niet getest met TruckersMP en niet met gamepads van elk merk.
  - Werkt er iets niet? In %APPDATA%\KSMIdleControl staat idle_control.log.

Verwijderen
  Windows Instellingen > Apps > KSM's idle control > Verwijderen.


ENGLISH
-------

What it does
  Set the engine speed while standing still with your cruise control buttons,
  like the idle speed control on a real truck.

How to use it
  Start the engine, stand still with the gearbox in neutral.
  Cruise +         raise the rpm in steps of 50; hold to keep going.
  Cruise -         lower the rpm; back at idle switches it off.
  Cruise on/off    off.
  Brake, clutch, selecting a gear, driving off or engine off: off at once.
  The accelerator pedal keeps working.

Buttons
  The plugin follows what you bound in the game to cruise control increase,
  decrease and on/off: wheel, button box, keyboard, mouse or gamepad, also
  combinations such as Shift + arrow. Nothing bound? Do that in the game under
  Options > Keys & Buttons. Changes are picked up automatically.

Installing
  1. Close the game.
  2. Run KSM_Idle_Control_Setup.exe and click Install.
     If Windows says "Windows protected your PC", click "More info" and then
     "Run anyway". (Or: right-click the file > Properties > Unblock.) This is
     because the program is not digitally signed.
  3. Start the game. If it asks whether the (SDK) plugin may load, choose OK.

Settings (optional)
  Press Windows + R, type  %APPDATA%\KSMIdleControl  and open settings.ini
  (the file appears after you have started the game once).
    step=50          rpm per press
    max_rpm=2000     highest rpm you can set
    ramp=50          how fast the rpm follows (rpm per second)
    repeat_ms=1000   time between steps while you hold the button
  Just save; it applies within 2 seconds, also while the game is running.

Good to know
  - If your (automatic) gearbox selects a gear by itself as soon as the rpm
    rises, the control stops and stays off until you restart the engine.
  - Made and tested with ETS2 1.62. The plugin only uses the official SCS SDK
    and does not modify the game.
  - Not tested with TruckersMP, nor with every brand of gamepad.
  - Something wrong? See idle_control.log in %APPDATA%\KSMIdleControl.

Removing
  Windows Settings > Apps > KSM's idle control > Uninstall.
