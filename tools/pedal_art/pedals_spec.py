"""
The eight pedals of shred-meOff: one entry each, in design pixels (a card is drawn at this size, then scaled to fit).
Shared by render_pedals.py (the Blender art) and gen_pedal_specs.py (the C++ table Source/UI/PedalSpecs.inc): keep them in one place.

Every pedal is an original design: the era and type of pedal sets the feeling (size, enclosure, knobs, switch, lettering, finish),
nothing is copied from a particular make: no names, logos or signature layouts.
"""

# knob art: 0 rubber (black, fluted), 1 dome (aluminium), 2 ivory (cream, pointer wedge), 3 chrome dome, 4 the yellow enamel set (the original Drive look)
# pointer: 0 line, 1 dot, 2 wedge
# foot art: 0 original chrome footswitch, 1 hex nut, 2 black cap
# font: 0 Archivo Medium, 1 SemiBold, 2 Bold, 3 Expanded ExtraBold, 4 Fraktur, 5 Grenze Gotisch, 6 Lobster (script)
PEDALS = [
    dict(block='Gate', wear=0.5, art='pedal_gate', w=150, h=336, finish='satin', color=(0.038, 0.04, 0.046), radius=7, lip=0, lipcolor=None, screws=False, rule=True,
         font=1, size=15, spacing=0.4, caps=True, name=(75, 30), align=0, ink=(0.96, 0.96, 0.97),
         knob=0, pointer=0, pointer_ink=(1, 1, 1), label_ink=(0.9, 0.9, 0.92),
         knobs=[(75, 90, 36), (75, 158, 36), (75, 226, 36)],
         foot=(75, 298, 60), footart=2, lamp=(75, 58, 4), lampstyle='round', led=(1.0, 0.18, 0.08)),
    dict(block='Comp', flake=0.3, wear=0.2, art='pedal_comp', w=172, h=300, finish='enamel', color=(0.16, 0.42, 0.66), radius=20, lip=16, lipcolor=(0.08, 0.24, 0.42), screws=False,
         font=6, size=30, spacing=0.0, caps=False, name=(86, 42), align=0, ink=(0.97, 0.93, 0.8),
         knob=2, pointer=0, pointer_ink=(0.1, 0.08, 0.06), label_ink=(0.97, 0.93, 0.8),
         knobs=[(52, 122, 60), (120, 122, 60)],
         foot=(86, 240, 64), footart=2, lamp=(86, 186, 8), lampstyle='jewel', led=(1.0, 0.2, 0.1), more=(86, 74)),
    dict(block='Boost', art='pedal_boost', w=230, h=330, finish='brushed', color=(0.8, 0.8, 0.82), radius=10, lip=0, lipcolor=None, screws=False,
         font=0, size=17, spacing=0.06, caps=False, name=(115, 30), align=0, ink=(0.08, 0.08, 0.09),
         knob=1, pointer=0, pointer_ink=(0.04, 0.04, 0.04), label_ink=(0.1, 0.1, 0.11),
         knobs=[(115, 100, 64), (45, 190, 28), (115, 190, 28), (185, 190, 28)],
         foot=(115, 284, 60), footart=0, lamp=(115, 238, 4), lampstyle='round', led=(1.0, 0.45, 0.08)),
    dict(block='Drive', wear=0.75, peel=0.4, art='pedal_drive', w=206, h=362, finish='enamel', color=(1.0, 0.86, 0.0), radius=20, lip=16, lipcolor=(0.78, 0.62, 0.0), screws=False,
         font=4, size=36, spacing=0.0, caps=False, name=(103, 44), align=0, ink=(0.72, 0.07, 0.05),
         knob=4, pointer=1, pointer_ink=(1, 1, 1), label_ink=(0.72, 0.07, 0.05),
         knobs=[(56, 126, 60), (150, 126, 60), (103, 216, 60)],
         foot=(103, 306, 64), footart=0, lamp=(178, 24, 6), lampstyle='round', led=(1.0, 0.18, 0.08)),
    dict(block='Mod', flake=0.55, wear=0.25, art='pedal_mod', w=252, h=352, finish='enamel', color=(0.06, 0.42, 0.43), radius=14, lip=16, lipcolor=(0.03, 0.24, 0.26), screws=False,
         font=3, size=19, spacing=0.12, caps=True, name=(126, 34), align=0, ink=(0.94, 0.98, 0.97),
         knob=0, pointer=0, pointer_ink=(1, 1, 1), label_ink=(0.9, 0.97, 0.96),
         knobs=[(76, 106, 54), (176, 106, 54), (76, 196, 54), (176, 196, 54)],
         foot=(126, 292, 64), footart=1, lamp=(222, 34, 6), lampstyle='square', led=(1.0, 0.8, 0.1)),
    dict(block='Chorus', wear=0.4, art='pedal_chorus', w=236, h=330, finish='hammer', color=(0.78, 0.17, 0.015), radius=16, lip=0, lipcolor=None, screws=True,
         font=2, size=22, spacing=0.1, caps=True, name=(118, 38), align=0, ink=(0.99, 0.94, 0.84),
         knob=1, pointer=0, pointer_ink=(0.04, 0.04, 0.04), label_ink=(0.99, 0.94, 0.84),
         knobs=[(72, 156, 68), (168, 114, 42), (168, 196, 42)],
         foot=(118, 270, 64), footart=2, lamp=(118, 72, 5), lampstyle='round', led=(1.0, 0.18, 0.08)),
    dict(block='Flanger', flake=0.8, wear=0.3, art='pedal_flanger', w=300, h=360, finish='enamel', color=(0.15, 0.008, 0.035), radius=16, lip=16, lipcolor=(0.08, 0.004, 0.02), screws=False,
         font=6, size=34, spacing=0.0, caps=False, name=(150, 46), align=0, ink=(0.93, 0.8, 0.45),
         knob=2, pointer=0, pointer_ink=(0.1, 0.08, 0.06), label_ink=(0.93, 0.8, 0.45),
         knobs=[(60, 128, 50), (150, 128, 50), (240, 128, 50), (104, 214, 50), (196, 214, 50)],
         foot=(150, 298, 64), footart=0, lamp=(262, 40, 6), lampstyle='jewel', led=(1.0, 0.2, 0.1)),
    dict(block='Trem', art='pedal_trem', w=218, h=316, finish='chrome', color=(0.8, 0.8, 0.82), radius=10, lip=0, lipcolor=None, screws=True,
         plate=(14, 14, 204, 302, (0.88, 0.82, 0.64)),
         font=1, size=17, spacing=0.3, caps=True, name=(109, 42), align=0, ink=(0.1, 0.08, 0.06),
         knob=3, pointer=0, pointer_ink=(0.05, 0.05, 0.05), label_ink=(0.1, 0.08, 0.06),
         knobs=[(52, 126, 44), (109, 126, 44), (166, 126, 44)],
         foot=(109, 258, 64), footart=0, lamp=(109, 200, 9), lampstyle='jewel', led=(1.0, 0.2, 0.1)),
    dict(block='Delay', wear=0.35, art='pedal_delay', w=320, h=400, finish='matte', color=(0.05, 0.05, 0.056), radius=12, lip=16, lipcolor=(0.02, 0.02, 0.024), screws=True,
         font=2, size=18, spacing=0.2, caps=True, name=(160, 30), align=0, ink=(0.94, 0.92, 0.88),
         knob=0, pointer=1, pointer_ink=(1, 1, 1), label_ink=(0.9, 0.88, 0.84),
         knobs=[(60, 214, 42), (133, 214, 42), (207, 214, 42), (280, 214, 42)],
         display=(28, 54, 292, 142),
         foot=(95, 336, 62), footart=2, foot2=(225, 336, 62), lamp=(95, 284, 5), lampstyle='round', led=(1.0, 0.18, 0.08), lamp2=(225, 284, 5), led2=(0.2, 0.9, 1.0), more=(284, 20)),
    dict(block='Reverb', flake=0.9, wear=0.3, art='pedal_reverb', w=360, h=400, finish='enamel', color=(0.035, 0.05, 0.2), radius=22, lip=16, lipcolor=(0.015, 0.025, 0.1), screws=False,
         stripes=True,
         font=3, size=20, spacing=0.2, caps=True, name=(180, 46), align=0, ink=(0.82, 0.86, 0.95),
         knob=1, pointer=0, pointer_ink=(0.04, 0.05, 0.1), label_ink=(0.82, 0.86, 0.95),
         knobs=[(60, 138, 46), (140, 138, 46), (220, 138, 46), (300, 138, 46),
                (52, 252, 38), (116, 252, 38), (180, 252, 38), (244, 252, 38), (308, 252, 38)],
         band=(204, 'SHIMMER'),
         foot=(180, 342, 66), footart=1, lamp=(326, 46, 6), lampstyle='round', led=(0.55, 0.45, 1.0)),
]
