# Issue 35: Textboxen unter Potis entfernen & gleiches Gehausedesign auf Pedale anwenden

Status: completed
Type: feature
Priority: high

## Anforderungen (User-Feedback)
1. **Entferne Textboxen unter den Potis:**
   - Echte Amps und Pedale haben keine digitalen Zahlen-Textboxen unter den Drehknopfen.
   - Alle Slider auf juce::Slider::NoTextBox umstellen.
   - Poti-Werte werden rein uber die Ziffern- und Strichskalen auf dem Faceplate/Pedal abgelesen.
   - Layout in resized() anpassen: Hohe der Slider entspricht exakt dem Knopf-Durchmesser.
2. **Gleiches Designprinzip auf die Pedale anwenden:**
   - Authentisches Stompbox-Gehause mit Vorbild-Charakter (Ibanez TS9, Boss SD-1, Marshall Bluesbreaker, Arbiter Fuzz Face, Dallas Rangemaster).
   - Pedalspezifische Gehausematerialien, Lackierungen und Formelemente (z. B. Boss gestufter Trittschalter mit Daumenschraube, TS9 Schaltwippe, verchromter 3PDT-Taster).
   - Rote Status-/Check-LED mit Chromfassung.
   - Poti-Beschriftungen eng direkt uber den Knopfen, grosse lesbare Ziffern und keine Textboxen.
