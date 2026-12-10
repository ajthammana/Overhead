#pragma once
// IATA (2-char) -> ICAO (3-letter) airline codes, used when a transponder
// broadcasts an IATA-style callsign (AS7907 instead of ASA7907).
// Generated from OpenFlights airlines.dat (active airlines that have a logo in
// the logo pack) plus hand-checked entries for US/Canada and carriers serving
// SEA and NYC. Only codes listed here count as airlines, so registrations that
// happen to start with two letters and a digit aren't misread.
// Registration prefixes JA, HL, RA, UR, EW, UK, UN are deliberately excluded.
//
// License note: this table is derived from the OpenFlights airline database
// (https://openflights.org/data), which is available under the Open Database
// License (ODbL) v1.0. This file is therefore distributed under the ODbL, not
// the MIT license that covers the rest of the project.

struct IataIcao { const char *iata, *icao; };

static const IataIcao IATA_TO_ICAO[] = {
  {"2J", "VBW"}, {"2K", "GLG"}, {"2L", "OAW"}, {"2P", "GAP"}, {"2Q", "SNC"}, {"3K", "JSA"},
  {"3M", "SIL"}, {"3R", "GAI"}, {"3U", "CSC"}, {"4A", "AKL"}, {"4B", "BTQ"}, {"4C", "ARE"},
  {"4D", "ASD"}, {"4G", "GZP"}, {"4H", "UBD"}, {"4N", "ANT"}, {"4U", "GWI"}, {"5B", "BSX"},
  {"5C", "ICL"}, {"5D", "SLI"}, {"5G", "SSV"}, {"5H", "FFV"}, {"5J", "CEB"}, {"5N", "AUL"},
  {"5X", "UPS"}, {"5Y", "GTI"}, {"5Z", "VVC"}, {"6B", "BLX"}, {"6E", "IGO"}, {"6H", "ISR"},
  {"6J", "SNJ"}, {"6R", "DRU"}, {"7C", "JJA"}, {"7E", "AWU"}, {"7F", "FAB"}, {"7G", "SFJ"},
  {"7L", "ERO"}, {"8C", "ATN"}, {"8E", "BRG"}, {"8F", "STP"}, {"8P", "PCO"}, {"8U", "AAW"},
  {"8V", "ACP"}, {"9E", "EDV"}, {"9K", "KAP"}, {"9R", "NSE"}, {"9S", "CQH"}, {"9U", "MLD"},
  {"A3", "AEE"}, {"A9", "TGZ"}, {"AA", "AAL"}, {"AB", "BER"}, {"AC", "ACA"}, {"AD", "AZU"},
  {"AE", "MDA"}, {"AF", "AFR"}, {"AH", "DAH"}, {"AI", "AIC"}, {"AJ", "NIG"}, {"AK", "AXM"},
  {"AM", "AMX"}, {"AN", "AAA"}, {"AQ", "AAH"}, {"AR", "ARG"}, {"AS", "ASA"}, {"AT", "RAM"},
  {"AV", "AVA"}, {"AX", "LOF"}, {"AY", "FIN"}, {"AZ", "ITY"}, {"B2", "BRU"}, {"B6", "JBU"},
  {"B7", "UIA"}, {"B8", "ERT"}, {"BA", "BAW"}, {"BC", "SKY"}, {"BD", "BMA"}, {"BE", "BEE"},
  {"BG", "BBC"}, {"BI", "RBA"}, {"BJ", "LBT"}, {"BL", "PIC"}, {"BP", "BOT"}, {"BR", "EVA"},
  {"BT", "BTI"}, {"BW", "BWA"}, {"BX", "ABL"}, {"BY", "TOM"}, {"C2", "CAP"}, {"C3", "KIS"},
  {"C5", "UCA"}, {"CA", "CCA"}, {"CC", "ABD"}, {"CF", "SDR"}, {"CG", "TOK"}, {"CH", "BMJ"},
  {"CI", "CAL"}, {"CJ", "CFE"}, {"CK", "CKK"}, {"CL", "CLH"}, {"CM", "CMP"}, {"CO", "COA"},
  {"CU", "CUB"}, {"CV", "CLX"}, {"CX", "CPA"}, {"CY", "CYP"}, {"CZ", "CSN"}, {"D3", "DAO"},
  {"D7", "XAX"}, {"DC", "GAO"}, {"DD", "NOK"}, {"DE", "CFG"}, {"DG", "SRQ"}, {"DL", "DAL"},
  {"DT", "DTA"}, {"DV", "VSV"}, {"DX", "DTR"}, {"E5", "RBG"}, {"EA", "EAL"}, {"EC", "TWN"},
  {"ED", "ABQ"}, {"EF", "EFA"}, {"EI", "EIN"}, {"EJ", "NEA"}, {"EK", "UAE"}, {"EL", "ANK"},
  {"EN", "DLA"}, {"EP", "IRC"}, {"ET", "ETH"}, {"EV", "ASQ"}, {"EY", "ETD"}, {"F8", "FLE"},
  {"F9", "FFT"}, {"FB", "LZB"}, {"FD", "AIQ"}, {"FF", "FRF"}, {"FG", "AFG"}, {"FI", "ICE"},
  {"FJ", "FJI"}, {"FL", "TRS"}, {"FM", "CSH"}, {"FP", "FRE"}, {"FR", "RYR"}, {"FU", "FXX"},
  {"FV", "SDM"}, {"FW", "IBX"}, {"FX", "FDX"}, {"FY", "FFM"}, {"FZ", "FDB"}, {"G4", "AAY"},
  {"G7", "GJS"}, {"G8", "GOW"}, {"G9", "ABY"}, {"GA", "GIA"}, {"GB", "ABX"}, {"GF", "GFA"},
  {"GG", "GUY"}, {"GL", "GRL"}, {"GM", "GER"}, {"GO", "KZU"}, {"GR", "AUR"}, {"GT", "GBL"},
  {"GZ", "RAR"}, {"H2", "SKU"}, {"H5", "RSY"}, {"H6", "HAG"}, {"HA", "HAL"}, {"HC", "HYM"},
  {"HD", "ADO"}, {"HF", "HLF"}, {"HM", "SEY"}, {"HO", "DKH"}, {"HP", "AWE"}, {"HR", "CUA"},
  {"HU", "CHH"}, {"HV", "TRA"}, {"HX", "CRK"}, {"HY", "UZB"}, {"I2", "IBS"}, {"IA", "IAW"},
  {"IB", "IBE"}, {"IE", "SOL"}, {"IG", "ISS"}, {"IJ", "SJO"}, {"IR", "IRA"}, {"IW", "WON"},
  {"IX", "AXB"}, {"IY", "IYE"}, {"IZ", "AIZ"}, {"J2", "AHY"}, {"J3", "PLR"}, {"J8", "BVT"},
  {"J9", "JZR"}, {"JB", "JBA"}, {"JF", "JAF"}, {"JJ", "TAM"}, {"JK", "JKK"}, {"JL", "JAL"},
  {"JM", "AJM"}, {"JQ", "JST"}, {"JR", "JOY"}, {"JS", "KOR"}, {"JT", "LNI"}, {"JU", "ASL"},
  {"JV", "BLS"}, {"JX", "SJX"}, {"JZ", "SKX"}, {"K4", "CKS"}, {"KB", "DRK"}, {"KC", "KZR"},
  {"KD", "WGN"}, {"KE", "KAL"}, {"KL", "KLM"}, {"KM", "AMC"}, {"KO", "AER"}, {"KQ", "KQA"},
  {"KU", "KAC"}, {"KX", "CAY"}, {"L6", "MAI"}, {"LA", "LAN"}, {"LG", "LGL"}, {"LH", "DLH"},
  {"LI", "LIA"}, {"LJ", "JNA"}, {"LM", "LAM"}, {"LN", "LAA"}, {"LO", "LOT"}, {"LP", "LPE"},
  {"LR", "LRC"}, {"LS", "EXS"}, {"LT", "LTU"}, {"LU", "LXP"}, {"LX", "SWR"}, {"LY", "ELY"},
  {"M5", "KEN"}, {"M7", "MAA"}, {"M8", "TNU"}, {"M9", "MSI"}, {"MB", "MNB"}, {"MD", "MDG"},
  {"ME", "MEA"}, {"MF", "CXA"}, {"MH", "MAS"}, {"MK", "MAU"}, {"ML", "MAV"}, {"MP", "MPH"},
  {"MQ", "ENY"}, {"MS", "MSR"}, {"MU", "CES"}, {"MW", "MYD"}, {"MX", "MXY"}, {"N0", "NBT"},
  {"N8", "NCR"}, {"NF", "AVN"}, {"NG", "LDA"}, {"NH", "ANA"}, {"NI", "PGA"}, {"NK", "NKS"},
  {"NP", "NIA"}, {"NQ", "AJX"}, {"NT", "IBB"}, {"NU", "JTA"}, {"NW", "NWA"}, {"NX", "AMU"},
  {"NY", "FXI"}, {"NZ", "ANZ"}, {"OA", "OAL"}, {"OD", "MXD"}, {"OG", "FPY"}, {"OH", "JIA"},
  {"OI", "ORC"}, {"OJ", "OLA"}, {"OK", "CSA"}, {"OM", "MGL"}, {"ON", "RON"}, {"OO", "SKW"},
  {"OQ", "CQN"}, {"OR", "TFL"}, {"OS", "AUA"}, {"OU", "CTN"}, {"OY", "OAE"}, {"OZ", "AAR"},
  {"P5", "RPB"}, {"PC", "PGT"}, {"PD", "POE"}, {"PG", "BKP"}, {"PH", "PAO"}, {"PI", "PDT"},
  {"PJ", "SPM"}, {"PK", "PIA"}, {"PM", "TOS"}, {"PN", "CHB"}, {"PO", "PAC"}, {"PR", "PAL"},
  {"PS", "AUI"}, {"PT", "PDT"}, {"PW", "PRF"}, {"PX", "ANG"}, {"PY", "SLM"}, {"PZ", "LAP"},
  {"Q5", "MLA"}, {"QF", "QFA"}, {"QH", "FLZ"}, {"QK", "JZA"}, {"QO", "OGN"}, {"QQ", "UTY"},
  {"QR", "QTR"}, {"QS", "TVS"}, {"QT", "TPA"}, {"QV", "LAO"}, {"QX", "QXE"}, {"QZ", "AWQ"},
  {"R3", "SYL"}, {"R5", "MAC"}, {"RB", "SYR"}, {"RC", "FLI"}, {"RE", "REA"}, {"RJ", "RJA"},
  {"RK", "RKA"}, {"RO", "ROT"}, {"RQ", "KMF"}, {"RS", "SKV"}, {"RV", "CPN"}, {"RW", "RPA"},
  {"S4", "RZO"}, {"S7", "SBI"}, {"SA", "SAA"}, {"SB", "ACI"}, {"SC", "CDG"}, {"SD", "SUD"},
  {"SE", "SEU"}, {"SG", "SEJ"}, {"SH", "SHA"}, {"SJ", "SJY"}, {"SK", "SAS"}, {"SN", "BEL"},
  {"SP", "SAT"}, {"SQ", "SIA"}, {"SR", "SWR"}, {"SS", "CRL"}, {"SU", "AFL"}, {"SV", "SVA"},
  {"SW", "NMB"}, {"SY", "SCX"}, {"T3", "EZE"}, {"T5", "TUA"}, {"T7", "TJT"}, {"TB", "TBZ"},
  {"TC", "ATC"}, {"TE", "LIL"}, {"TF", "SCW"}, {"TG", "THA"}, {"TK", "THY"}, {"TL", "ANO"},
  {"TN", "THT"}, {"TO", "TVF"}, {"TP", "TAP"}, {"TR", "TGW"}, {"TS", "TSC"}, {"TT", "TGW"},
  {"TU", "TAR"}, {"TW", "TWB"}, {"TX", "FWI"}, {"U2", "EZY"}, {"U3", "AIA"}, {"U6", "SVR"},
  {"UA", "UAL"}, {"UB", "UBA"}, {"UG", "TUI"}, {"UJ", "LMU"}, {"UL", "ALK"}, {"UM", "AZW"},
  {"UO", "HKE"}, {"UP", "BHS"}, {"US", "USA"}, {"UT", "UTA"}, {"UU", "REU"}, {"UX", "AEA"},
  {"UZ", "BRQ"}, {"V0", "VCV"}, {"V3", "KRP"}, {"V7", "VOE"}, {"V8", "VAS"}, {"VA", "VOZ"},
  {"VB", "VIV"}, {"VI", "VDA"}, {"VJ", "RAC"}, {"VN", "HVN"}, {"VR", "TCV"}, {"VS", "VIR"},
  {"VT", "VTA"}, {"VW", "TAO"}, {"VX", "VRD"}, {"VY", "VLG"}, {"W5", "IRM"}, {"W6", "WZZ"},
  {"WB", "RWD"}, {"WF", "WIF"}, {"WK", "EDW"}, {"WN", "SWA"}, {"WR", "WEN"}, {"WS", "WJA"},
  {"WX", "BCY"}, {"WY", "OMA"}, {"WZ", "RWZ"}, {"XA", "XAU"}, {"XE", "BTA"}, {"XK", "CCM"},
  {"XL", "LNE"}, {"XP", "VXP"}, {"XQ", "SXS"}, {"XT", "AXL"}, {"XY", "KNE"}, {"Y4", "VOI"},
  {"Y5", "AWA"}, {"Y8", "MRS"}, {"YL", "LLM"}, {"YS", "RAE"}, {"YV", "ASH"}, {"YW", "ANE"},
  {"YX", "RPA"}, {"Z8", "AZN"}, {"ZE", "ESR"}, {"ZG", "TZP"}, {"ZH", "CSZ"}, {"ZL", "RXA"},
  {"ZW", "AWI"},
};
