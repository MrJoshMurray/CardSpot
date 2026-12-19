# Callsign prefix -> (flag code, short name), from the ITU allocation table, plus the UK nations and Crown
# dependencies and a few well-known territories that use their own prefix. Flag codes are flag-icons' file names.
# gen.py turns this into src/model/callsign_country_table.inc and assets/images/flags/*.png.

NAMES = {
    'ad': 'Andorra', 'ae': 'UAE', 'af': 'Afghanistan', 'ag': 'Antigua', 'al': 'Albania', 'am': 'Armenia',
    'ao': 'Angola', 'ar': 'Argentina', 'at': 'Austria', 'au': 'Australia', 'aw': 'Aruba', 'ax': 'Aland',
    'az': 'Azerbaijan', 'ba': 'Bosnia', 'bb': 'Barbados', 'bd': 'Bangladesh', 'be': 'Belgium',
    'bf': 'Burkina Faso', 'bg': 'Bulgaria', 'bh': 'Bahrain', 'bi': 'Burundi', 'bj': 'Benin', 'bm': 'Bermuda',
    'bn': 'Brunei', 'bo': 'Bolivia', 'br': 'Brazil', 'bs': 'Bahamas', 'bt': 'Bhutan', 'bw': 'Botswana',
    'by': 'Belarus', 'bz': 'Belize', 'ca': 'Canada', 'cd': 'DR Congo', 'cf': 'C. African Rep',
    'cg': 'Congo', 'ch': 'Switzerland', 'ci': "Cote d'Ivoire", 'ck': 'Cook Islands', 'cl': 'Chile',
    'cm': 'Cameroon', 'cn': 'China', 'co': 'Colombia', 'cr': 'Costa Rica', 'cu': 'Cuba', 'cv': 'Cape Verde',
    'cw': 'Curacao', 'cy': 'Cyprus', 'cz': 'Czechia', 'de': 'Germany', 'dj': 'Djibouti', 'dk': 'Denmark',
    'dm': 'Dominica', 'do': 'Dominican Rep', 'dz': 'Algeria', 'ec': 'Ecuador', 'ee': 'Estonia', 'eg': 'Egypt',
    'er': 'Eritrea', 'es': 'Spain', 'et': 'Ethiopia', 'fi': 'Finland', 'fj': 'Fiji', 'fk': 'Falklands',
    'fm': 'Micronesia', 'fo': 'Faroe Islands', 'fr': 'France', 'ga': 'Gabon', 'gb': 'UK',
    'gb-eng': 'England', 'gb-sct': 'Scotland', 'gb-wls': 'Wales', 'gb-nir': 'N. Ireland',
    'gd': 'Grenada', 'ge': 'Georgia', 'gf': 'French Guiana', 'gg': 'Guernsey', 'gh': 'Ghana', 'gi': 'Gibraltar',
    'gl': 'Greenland', 'gm': 'Gambia', 'gn': 'Guinea', 'gp': 'Guadeloupe', 'gq': 'Eq. Guinea', 'gr': 'Greece',
    'gt': 'Guatemala', 'gu': 'Guam', 'gw': 'Guinea-Bissau', 'gy': 'Guyana', 'hk': 'Hong Kong', 'hn': 'Honduras',
    'hr': 'Croatia', 'ht': 'Haiti', 'hu': 'Hungary', 'id': 'Indonesia', 'ie': 'Ireland', 'il': 'Israel',
    'im': 'Isle of Man', 'in': 'India', 'iq': 'Iraq', 'ir': 'Iran', 'is': 'Iceland', 'it': 'Italy',
    'je': 'Jersey', 'jm': 'Jamaica', 'jo': 'Jordan', 'jp': 'Japan', 'ke': 'Kenya', 'kg': 'Kyrgyzstan',
    'kh': 'Cambodia', 'ki': 'Kiribati', 'km': 'Comoros', 'kn': 'St Kitts', 'kp': 'North Korea',
    'kr': 'South Korea', 'kw': 'Kuwait', 'ky': 'Cayman Islands', 'kz': 'Kazakhstan', 'la': 'Laos',
    'lb': 'Lebanon', 'lc': 'St Lucia', 'li': 'Liechtenstein', 'lk': 'Sri Lanka', 'lr': 'Liberia',
    'ls': 'Lesotho', 'lt': 'Lithuania', 'lu': 'Luxembourg', 'lv': 'Latvia', 'ly': 'Libya', 'ma': 'Morocco',
    'mc': 'Monaco', 'md': 'Moldova', 'me': 'Montenegro', 'mg': 'Madagascar', 'mh': 'Marshall Islands',
    'mk': 'North Macedonia', 'ml': 'Mali', 'mm': 'Myanmar', 'mn': 'Mongolia', 'mo': 'Macao',
    'mq': 'Martinique', 'mr': 'Mauritania', 'mt': 'Malta', 'mu': 'Mauritius', 'mv': 'Maldives', 'mw': 'Malawi',
    'mx': 'Mexico', 'my': 'Malaysia', 'mz': 'Mozambique', 'na': 'Namibia', 'nc': 'New Caledonia',
    'ne': 'Niger', 'ng': 'Nigeria', 'ni': 'Nicaragua', 'nl': 'Netherlands', 'no': 'Norway', 'np': 'Nepal',
    'nr': 'Nauru', 'nu': 'Niue', 'nz': 'New Zealand', 'om': 'Oman', 'pa': 'Panama', 'pe': 'Peru',
    'pf': 'French Polynesia', 'pg': 'Papua New Guinea', 'ph': 'Philippines', 'pk': 'Pakistan', 'pl': 'Poland',
    'pm': 'St Pierre', 'pr': 'Puerto Rico', 'ps': 'Palestine', 'pt': 'Portugal', 'pw': 'Palau',
    'py': 'Paraguay', 'qa': 'Qatar', 're': 'Reunion', 'ro': 'Romania', 'rs': 'Serbia', 'ru': 'Russia',
    'rw': 'Rwanda', 'sa': 'Saudi Arabia', 'sb': 'Solomon Islands', 'sc': 'Seychelles', 'sd': 'Sudan',
    'se': 'Sweden', 'sg': 'Singapore', 'sh': 'St Helena', 'si': 'Slovenia', 'sk': 'Slovakia',
    'sl': 'Sierra Leone', 'sm': 'San Marino', 'sn': 'Senegal', 'so': 'Somalia', 'sr': 'Suriname',
    'ss': 'South Sudan', 'st': 'Sao Tome', 'sv': 'El Salvador', 'sx': 'Sint Maarten', 'sy': 'Syria',
    'sz': 'Eswatini', 'tc': 'Turks & Caicos', 'td': 'Chad', 'tg': 'Togo', 'th': 'Thailand', 'tj': 'Tajikistan',
    'tl': 'Timor-Leste', 'tm': 'Turkmenistan', 'tn': 'Tunisia', 'to': 'Tonga', 'tr': 'Turkey',
    'tt': 'Trinidad', 'tv': 'Tuvalu', 'tw': 'Taiwan', 'tz': 'Tanzania', 'ua': 'Ukraine', 'ug': 'Uganda',
    'us': 'USA', 'uy': 'Uruguay', 'uz': 'Uzbekistan', 'va': 'Vatican', 'vc': 'St Vincent', 've': 'Venezuela',
    'vg': 'BVI', 'vi': 'US Virgin Is', 'vn': 'Vietnam', 'vu': 'Vanuatu', 'wf': 'Wallis & Futuna',
    'ws': 'Samoa', 'xk': 'Kosovo', 'ye': 'Yemen', 'yt': 'Mayotte', 'za': 'South Africa', 'zm': 'Zambia',
    'zw': 'Zimbabwe', 'un': 'United Nations', 'bl': 'St Barthelemy', 'mf': 'St Martin', 'io': 'Chagos',
    'bq': 'Bonaire',
}
# Overrides where the flag is the same but the name is more useful.
EXTRA_NAMES = {
    'us-ak': ('us', 'Alaska'), 'us-hi': ('us', 'Hawaii'),
}

# "AB-AD" is AB, AC, AD; "K" is every callsign starting K. Longer prefixes win.
BLOCKS = """
A2 bw | A3 to | A4 om | A5 bt | A6 ae | A7 qa | A8 lr | A9 bh | AA-AL us | AM-AO es | AP-AS pk | AT-AW in
AX au | AY-AZ ar
B cn | BM-BQ tw | BU-BX tw
C2 nr | C3 ad | C4 cy | C5 gm | C6 bs | C8-C9 mz | CA-CE cl | CF-CK ca | CL-CM cu | CN ma | CO cu | CP bo
CQ-CU pt | CV-CX uy | CY-CZ ca
D2-D3 ao | D4 cv | D5 lr | D6 km | D7-D9 kr | DA-DR de | DS-DT kr | DU-DZ ph
E2 th | E3 er | E4 ps | E5 ck | E6 nu | E7 ba | EA-EH es | EI-EJ ie | EK am | EL lr | EM-EO ua | EP-EQ ir
ER md | ES ee | ET et | EU-EW by | EX kg | EY tj | EZ tm
F fr | FG gp | FH yt | FJ bl | FK nc | FM mq | FO pf | FP pm | FR re | FS mf | FW wf | FY gf
G gb-eng | GB gb | GD gb-im | GT gb-im | GI gb-nir | GN gb-nir | GJ gb-je | GH gb-je | GM gb-sct | GS gb-sct
GU gb-gg | GP gb-gg | GW gb-wls | GC gb-wls
M gb-eng | MB gb | MD gb-im | MT gb-im | MI gb-nir | MN gb-nir | MJ gb-je | MH gb-je | MM gb-sct | MS gb-sct
MU gb-gg | MP gb-gg | MW gb-wls | MC gb-wls
2 gb-eng | 2D gb-im | 2T gb-im | 2I gb-nir | 2N gb-nir | 2J gb-je | 2H gb-je | 2M gb-sct | 2S gb-sct
2U gb-gg | 2P gb-gg | 2W gb-wls | 2C gb-wls
H2 cy | H3 pa | H4 sb | H6-H7 ni | H8-H9 pa | HA hu | HB ch | HB0 li | HC-HD ec | HE ch | HF pl | HG hu
HH ht | HI do | HJ-HK co | HL kr | HM kp | HN iq | HO-HP pa | HQ-HR hn | HS th | HT ni | HU sv | HV va
HW-HY fr | HZ sa
I it
J2 dj | J3 gd | J4 gr | J5 gw | J6 lc | J7 dm | J8 vc | JA-JS jp | JT-JV mn | JW-JX no | JY jo | JZ id
K us | KH6 us-hi | KL7 us-ak | KP4 pr | KP3 pr | KP2 vi | KH2 gu
NH6 us-hi | NL7 us-ak | NP4 pr | NP2 vi | WH6 us-hi | WL7 us-ak | WP4 pr | WP2 vi | AH6 us-hi | AL7 us-ak
L2-L9 ar | LA-LN no | LO-LW ar | LX lu | LY lt | LZ bg
N us
OA-OC pe | OD lb | OE at | OF-OJ fi | OH0 ax | OK-OL cz | OM sk | ON-OT be | OU-OZ dk | OX gl | OY fo
P2 pg | P3 cy | P4 aw | P5 kp | PA-PI nl | PJ2 cw | PJ4 bq | PJ7 sx | PK-PO id | PP-PY br | PZ sr
R ru
S2-S3 bd | S5 si | S6 sg | S7 sc | S8 za | S9 st | SA-SM se | SN-SR pl | SS eg | ST sd | SU eg | SV-SZ gr
T2 tv | T3 ki | T4 cu | T5 so | T6 af | T7 sm | T8 pw | TA-TC tr | TD gt | TE cr | TF is | TG gt | TH fr
TI cr | TJ cm | TK fr | TL cf | TM fr | TN cg | TO-TQ fr | TR ga | TS tn | TT td | TU ci | TV-TX fr | TY bj
TZ ml
UA-UI ru | UJ-UM uz | UN-UQ kz | UR-UZ ua
V2 ag | V3 bz | V4 kn | V5 na | V6 fm | V7 mh | V8 bn | VA-VG ca | VH-VN au | VO ca | VP gb | VQ gb
VP2V vg | VP5 tc | VP8 fk | VP9 bm | VQ9 io | VR hk | VS gb | VT-VW in | VX-VY ca | VZ au
W us
XA-XI mx | XJ-XO ca | XP gl | XQ-XR cl | XS cn | XT bf | XU kh | XV vn | XW la | XX mo | XY-XZ mm
Y2-Y9 de | YA af | YB-YH id | YI iq | YJ vu | YK sy | YL lv | YM tr | YN ni | YO-YR ro | YS sv | YT-YU rs
YV-YY ve | YZ rs
Z2 zw | Z3 mk | Z6 xk | Z8 ss | ZA al | ZB-ZJ gb | ZB2 gi | ZD7 sh | ZF ky | ZK-ZM nz | ZN-ZO gb | ZP py
ZQ gb | ZR-ZU za | ZV-ZZ br
3A mc | 3B mu | 3C gq | 3DA sz | 3D2 fj | 3E-3F pa | 3G cl | 3H-3U cn | 3V tn | 3W vn | 3X gn | 3Y no
3Z pl | 4A-4C mx | 4D-4I ph | 4J-4K az | 4L ge | 4M ve | 4O me | 4P-4S lk | 4T pe | 4U un | 4V ht | 4W tl
4X-4Z il | 5A ly | 5B cy | 5C-5G ma | 5H-5I tz | 5J-5K co | 5L-5M lr | 5N-5O ng | 5P-5Q dk | 5R-5S mg
5T mr | 5U ne | 5V tg | 5W ws | 5X ug | 5Y-5Z ke | 6A-6B eg | 6C sy | 6D-6J mx | 6K-6N kr | 6O so
6P-6S pk | 6T-6U sd | 6V-6W sn | 6X mg | 6Y jm | 6Z lr | 7A-7I id | 7J-7N jp | 7O ye | 7P ls | 7Q mw
7R dz | 7S se | 7T-7Y dz | 7Z sa | 8A-8I id | 8J-8N jp | 8O bw | 8P bb | 8Q mv | 8R gy | 8S se
8T-8Y in | 8Z sa | 9A hr | 9B-9D ir | 9E-9F et | 9G gh | 9H mt | 9I-9J zm | 9K kw | 9L sl | 9M my | 9N np
9O-9T cd | 9U bi | 9V sg | 9W my | 9X rw | 9Y-9Z tt
"""
# The Crown dependencies use their own flags, not the UK's.
ALIAS = {'gb-im': 'im', 'gb-je': 'je', 'gb-gg': 'gg'}
