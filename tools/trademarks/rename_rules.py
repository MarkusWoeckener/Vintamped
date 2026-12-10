"""Rename list for issue #80: trademark names -> neutral identifiers (see rename_trademarks.py)."""
import re
# Explicit renames (token -> new). Checked before the generic rules.
EXPLICIT = {
    # pedals (Bluesbreaker pedal vs. amp)
    'MarshallBluesbreaker': 'BritBluesOD', 'PedalBluesbreaker': 'PedalBritBluesOD',
    'pedalBluesbreaker_': 'pedalBritBluesOD_', 'getBluesbreakerPedal': 'getBritBluesODPedal',
    'testMarshallBluesbreaker': 'testBritBluesOD', 'setBluesbreakerFirstVersion': 'setBritBluesODFirstVersion',
    'getBluesbreakerFirstVersion': 'getBritBluesODFirstVersion', 'bluesbreaker_pedal': 'brit_blues_od_pedal',
    'TubeScreamerTS9': 'GreenOD9', 'testTubeScreamerTS9': 'testGreenOD9',
    'SuperOverdriveSD1': 'YellowAsymOD', 'testSuperOverdriveSD1': 'testYellowAsymOD',
    # amps / rigs
    'Bluesbreaker62': 'BritKT66_62', 'bluesbreaker_1962': 'brit_kt66_62', 'output_bluesbreaker62': 'output_brit_kt66_62',
    'testRig1Bluesbreaker': 'testRig1BritKT66_62', 'testRig2TweedBassman': 'testRig2Tweed59',
    'testRig3BlackfaceDeluxe': 'testRig3Blackface65', 'tweed_bassman_5f6a': 'tweed_5f6a',
    'AC30TopBoost': 'ClassA30ToneUnit', 'ac30_top_boost': 'class_a30_tone_unit',
    'testVoxAC30CutControl': 'testClassA30CutControl', 'testVoxAC30DynamicBehavior': 'testClassA30DynamicBehavior',
    'JCM800_2203': 'BritLead2203', 'kJCM800_2203': 'kBritLead2203', 'kJCM800_2204': 'kBritLead2204',
    # cabinets
    'BluesbreakerAlnico2x12': 'OpenBackAlnico2x12', 'BluesbreakerCabinet': 'OpenBackAlnicoCabinet',
    'BluesbreakerCabinetData': 'OpenBackAlnicoCabinetData', 'bluesbreakerCabIR_': 'openBackAlnicoCabIR_',
    'bluesbreakerCabLength_': 'openBackAlnicoCabLength_', 'bluesbreakerResponse': 'openBackAlnicoResponse',
    'bluesbreaker_cabinet_tests': 'open_back_alnico_cabinet_tests', 'test_bluesbreaker_cabinet': 'test_open_back_alnico_cabinet',
    'check_bluesbreaker_cabinet_response': 'check_open_back_alnico_cabinet_response',
    'generate_bluesbreaker_cabinet': 'generate_open_back_alnico_cabinet',
    'Deluxe1x12': 'Blackface1x12', 'deluxeC12N': 'blackfaceC12N', 'deluxeC12NResponse': 'blackfaceC12NResponse',
    'deluxeC12NReferenceDb': 'blackfaceC12NReferenceDb',
    'Vintage30_4x12': 'Brit60W4x12', 'Greenback4x12': 'Brit25W4x12',
    'BassmanCabinet': 'Tweed4x10Cabinet', 'bassmanCabIR_': 'tweed4x10CabIR_', 'bassmanCabLength_': 'tweed4x10CabLength_',
    'Accutronics_4AB3C1B': 'Tank4AB3C1B', 'Accutronics_9AB3C1B': 'Tank9AB3C1B',
    # tubes / data sheets
    'EL84Mullard': 'EL84DataSheet', 'mullardOperatingPoint': 'dataSheetOperatingPoint',
    'digitize_celestion_chart': 'digitize_speaker_chart',
    # product
    'WDFGUITARRIG': 'VINTAMPED', 'R1_vox': 'R1_classA30', 'R2_vox': 'R2_classA30', 'vintage30': 'brit60W',
}
# Bare words whose meaning depends on context: (code, key)
BARE = {
    'Bluesbreaker': ('BritBluesOD', 'BritBluesOD'),   # PedalType::Bluesbreaker (ToneStackType handled by pre-edit)
    'bluesbreaker': ('britBluesOD', 'brit_blues_od'),
    'ts9': ('greenOD9', 'green_od9'), 'TS9': ('GreenOD9', 'GreenOD9'),
    'sd1': ('yellowAsymOD', 'yellow_asym_od'), 'SD1': ('YellowAsymOD', 'YellowAsymOD'),
    'fuzzface': ('roundFuzzGe', 'round_fuzz_ge'),
    'ac30': ('classA30', 'class_a30'), 'bassman': ('tweed', 'tweed'), 'jcm': ('britLead', 'brit_lead'),
    'deluxe': ('blackface', 'blackface'), 'marshall': ('brit', 'brit'), 'rangemaster': ('trebleBooster', 'treble_booster'),
    'jcm800': ('britLead', 'brit_lead'),
}
# (regex on token, Pascal, camel, snake). Order matters.
GENERIC = [
    (r'WDFGuitarRig', 'Vintamped', 'vintamped', 'vintamped'),
    (r'VoxAC30', 'ClassA30', 'classA30', 'class_a30'),
    (r'JCM800', 'BritLead', 'britLead', 'brit_lead'),
    (r'JCM', 'BritLead', 'britLead', 'brit_lead'),
    (r'JTM45', 'BritKT66', 'britKT66', 'brit_kt66'),
    (r'AC30', 'ClassA30', 'classA30', 'class_a30'),
    (r'TopBoost|Top_Boost', 'ToneUnit', 'toneUnit', 'tone_unit'),
    (r'Vox', 'ClassA30', 'classA30', 'class_a30'),
    (r'Bassman', 'Tweed', 'tweed', 'tweed'),
    (r'Fender', 'Tweed', 'tweed', 'tweed'),
    (r'Bluesbreaker', 'BritKT66', 'britKT66', 'brit_kt66'),
    (r'Marshall', 'Brit', 'brit', 'brit'),
    (r'TS9', 'GreenOD9', 'greenOD9', 'green_od9'),
    (r'SD1', 'YellowAsymOD', 'yellowAsymOD', 'yellow_asym_od'),
    (r'FuzzFace|Fuzz_Face', 'RoundFuzzGe', 'roundFuzzGe', 'round_fuzz_ge'),
    (r'Rangemaster', 'TrebleBooster', 'trebleBooster', 'treble_booster'),
    (r'Greenback', 'Brit25W', 'brit25W', 'brit25w'),
    (r'Vintage30', 'Brit60W', 'brit60W', 'brit60w'),
    (r'TungSol', 'Tube', 'tube', 'tube'),
    (r'GE(?=12A[XY]7)', 'DataSheet', 'dataSheet', 'data_sheet_'),
    (r'Deluxe', 'AB763', 'ab763', 'ab763'),
]
PROTECT = {'bassman_ground', 'bassman_power', 'bassman_standby_play', 'jcm800_model', 'pedal_ts9_mod'}
FALSE_POSITIVE = {'getWindingCurrent', 'kEventWindowSec', 'predicts90'}

CANON = ['']
def _style(tok, start, end):
    seg = tok[start:end]
    if seg.isupper() and tok.upper() == tok and any(ch.islower() for ch in CANON[0]):
        return 'upper'
    if seg[0].isupper():
        return 'pascal'
    if re.fullmatch(r'[a-z0-9_]+', tok):
        return 'snake'
    return 'camel'

def generic(tok):
    out = tok
    for pat, P, c, s in GENERIC:
        CANON[0] = pat
        def rep(m):
            st = _style(m.string, m.start(), m.end())
            r = {'pascal': P, 'camel': c, 'snake': s, 'upper': P.upper()}[st]
            if st == 'camel' and m.start() > 0: r = P
            if st == 'snake' and r.endswith('_') and m.end() < len(m.string) and m.string[m.end()] == '_': r = r[:-1]
            return r
        out = re.sub(pat, rep, out, flags=re.I)
    return out

def rename(tok, ctx):
    """ctx: 'code' or 'key'. Returns new token or None."""
    if tok in FALSE_POSITIVE or tok in PROTECT: return None
    if tok in EXPLICIT: return EXPLICIT[tok]
    if tok in BARE: return BARE[tok][0 if ctx == 'code' else 1]
    new = generic(tok)
    return new if new != tok else None
