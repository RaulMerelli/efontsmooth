#include "fontengine/core/FontEngineLanguage.h"
#include "fontengine/core/FontEngineLanguageIso639.h"

#include <stddef.h>

static uint32_t pack_language_tag(char a, char b, char c, char d)
{
    return ((uint32_t)(unsigned char)a << 24) | ((uint32_t)(unsigned char)b << 16) |
           ((uint32_t)(unsigned char)c << 8) | (uint32_t)(unsigned char)d;
}

static char ascii_lower(char value)
{
    return value >= 'A' && value <= 'Z' ? (char)(value + ('a' - 'A')) : value;
}

typedef struct LanguageSubtag {
    uint32_t offset;
    uint32_t length;
} LanguageSubtag;

static int ascii_alpha(char value)
{
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

static int ascii_digit(char value)
{
    return value >= '0' && value <= '9';
}

static int subtag_alpha(const char *language, const LanguageSubtag *subtag)
{
    uint32_t index;
    for (index = 0u; index < subtag->length; ++index) {
        if (!ascii_alpha(language[subtag->offset + index]))
            return 0;
    }
    return 1;
}

static int subtag_alnum(const char *language, const LanguageSubtag *subtag)
{
    uint32_t index;
    for (index = 0u; index < subtag->length; ++index) {
        if (!ascii_alpha(language[subtag->offset + index]) && !ascii_digit(language[subtag->offset + index]))
            return 0;
    }
    return 1;
}

static int is_grandfathered_tag(const char *language)
{
    static const char *const tags[] = {
        "art-lojban", "cel-gaulish", "en-gb-oed", "i-ami",      "i-bnn",     "i-default", "i-enochian",
        "i-hak",      "i-klingon",   "i-lux",     "i-mingo",    "i-navajo",  "i-pwn",     "i-tao",
        "i-tay",      "i-tsu",       "no-bok",    "no-nyn",     "sgn-be-fr", "sgn-be-nl", "sgn-ch-de",
        "zh-guoyu",   "zh-hakka",    "zh-min",    "zh-min-nan", "zh-xiang"};
    uint32_t index;
    for (index = 0u; index < (uint32_t)(sizeof(tags) / sizeof(tags[0])); ++index) {
        const char *left = language;
        const char *right = tags[index];
        while (*left != '\0' && *left == *right) {
            ++left;
            ++right;
        }
        if (*left == '\0' && *right == '\0')
            return 1;
    }
    return 0;
}

static int parse_bcp47_primary(const char *language, uint32_t length, char primary[9],
                               uint32_t *primary_length, int *chinese_traditional, char chinese_region[3])
{
    LanguageSubtag subtags[32], variants[32];
    char normalized[64];
    uint32_t count = 0u, start = 0u, index, cursor, variant_count = 0u;
    unsigned char singleton_seen[36] = {0};
    int zh;
    if (language == 0 || primary == 0 || primary_length == 0 || chinese_traditional == 0 ||
        chinese_region == 0 || length == 0u || length > 63u)
        return 0;
    for (cursor = 0u; cursor <= length; ++cursor) {
        if (cursor == length || language[cursor] == '-') {
            if (cursor == start || cursor - start > 8u || count >= 32u)
                return 0;
            subtags[count].offset = start;
            subtags[count].length = cursor - start;
            ++count;
            start = cursor + 1u;
        } else if (!ascii_alpha(language[cursor]) && !ascii_digit(language[cursor])) {
            return 0;
        }
    }
    for (cursor = 0u; cursor < length; ++cursor)
        normalized[cursor] = ascii_lower(language[cursor]);
    normalized[length] = '\0';
    *primary_length = 0u;
    *chinese_traditional = 0;
    chinese_region[0] = '\0';
    if (is_grandfathered_tag(normalized))
        return 1;
    if (subtags[0].length == 1u && ascii_lower(language[subtags[0].offset]) == 'x') {
        if (count < 2u)
            return 0;
        for (index = 1u; index < count; ++index) {
            if (!subtag_alnum(language, &subtags[index]))
                return 0;
        }
        return 1;
    }
    if (!subtag_alpha(language, &subtags[0]) ||
        !((subtags[0].length >= 2u && subtags[0].length <= 3u) || subtags[0].length == 4u ||
          (subtags[0].length >= 5u && subtags[0].length <= 8u)))
        return 0;
    index = 0u;
    if (subtags[0].length <= 3u) {
        uint32_t extlang_count = 0u;
        while (index + 1u < count && subtags[index + 1u].length == 3u &&
               subtag_alpha(language, &subtags[index + 1u]) && extlang_count < 3u) {
            ++index;
            ++extlang_count;
        }
    }
    ++index;
    zh = subtags[0].length == 2u && ascii_lower(language[subtags[0].offset]) == 'z' &&
         ascii_lower(language[subtags[0].offset + 1u]) == 'h';
    if (index < count && subtags[index].length == 4u && subtag_alpha(language, &subtags[index])) {
        if (zh && ascii_lower(language[subtags[index].offset]) == 'h' &&
            ascii_lower(language[subtags[index].offset + 1u]) == 'a' &&
            ascii_lower(language[subtags[index].offset + 2u]) == 'n' &&
            ascii_lower(language[subtags[index].offset + 3u]) == 't')
            *chinese_traditional = 1;
        ++index;
    }
    if (index < count && ((subtags[index].length == 2u && subtag_alpha(language, &subtags[index])) ||
                          (subtags[index].length == 3u && ascii_digit(language[subtags[index].offset]) &&
                           ascii_digit(language[subtags[index].offset + 1u]) &&
                           ascii_digit(language[subtags[index].offset + 2u])))) {
        if (zh && subtags[index].length == 2u) {
            char first = ascii_lower(language[subtags[index].offset]);
            char second = ascii_lower(language[subtags[index].offset + 1u]);
            chinese_region[0] = first;
            chinese_region[1] = second;
            chinese_region[2] = '\0';
            if ((first == 't' && second == 'w') || (first == 'h' && second == 'k') ||
                (first == 'm' && second == 'o'))
                *chinese_traditional = 1;
        }
        ++index;
    }
    while (index < count && subtag_alnum(language, &subtags[index]) &&
           (subtags[index].length >= 5u ||
            (subtags[index].length == 4u && ascii_digit(language[subtags[index].offset])))) {
        for (cursor = 0u; cursor < variant_count; ++cursor) {
            uint32_t offset;
            if (variants[cursor].length != subtags[index].length)
                continue;
            for (offset = 0u; offset < subtags[index].length; ++offset) {
                if (ascii_lower(language[variants[cursor].offset + offset]) !=
                    ascii_lower(language[subtags[index].offset + offset]))
                    break;
            }
            if (offset == subtags[index].length)
                return 0;
        }
        variants[variant_count++] = subtags[index++];
    }
    while (index < count && subtags[index].length == 1u &&
           ascii_lower(language[subtags[index].offset]) != 'x') {
        char singleton = ascii_lower(language[subtags[index].offset]);
        uint32_t slot =
            ascii_digit(singleton) ? (uint32_t)(singleton - '0') : 10u + (uint32_t)(singleton - 'a');
        uint32_t first_extension = index + 1u;
        if (singleton_seen[slot] != 0u)
            return 0;
        singleton_seen[slot] = 1u;
        index = first_extension;
        while (index < count && subtags[index].length >= 2u) {
            if (!subtag_alnum(language, &subtags[index]))
                return 0;
            ++index;
        }
        if (index == first_extension)
            return 0;
    }
    if (index < count && subtags[index].length == 1u && ascii_lower(language[subtags[index].offset]) == 'x') {
        ++index;
        if (index == count)
            return 0;
        while (index < count) {
            if (!subtag_alnum(language, &subtags[index]))
                return 0;
            ++index;
        }
    }
    if (index != count)
        return 0;
    *primary_length = subtags[0].length;
    for (index = 0u; index < *primary_length; ++index)
        primary[index] = ascii_lower(language[subtags[0].offset + index]);
    primary[*primary_length] = '\0';
    return 1;
}

/* Unique ISO 639 IDs from the OpenType language-system registry.
 * Codes assigned to multiple tags are omitted; callers can select those tags explicitly. */
typedef struct LanguageIso639Records {
    char rows[886][7];
    char terminal_nul;
} LanguageIso639Records;

static const LanguageIso639Records language_iso639_records = {
    {
        "aaqAAQ ", "aarAFR ", "abkABK ", "abqABA ", "absCPP ", "achACH ", "acyACY ", "adaDNG ", "adyADY ",
        "afsCPP ", "aguMYN ", "ahgAGW ", "ahtATH ", "aigCPP ", "aioAIO ", "aiwARI ", "akaAKA ", "altALT ",
        "amfHBN ", "amhAMH ", "amwSYR ", "angANG ", "aoaCPP ", "apaATH ", "apjATH ", "apkATH ", "aplATH ",
        "apmATH ", "apwATH ", "argARG ", "arnMAP ", "asmASM ", "astAST ", "athATH ", "atjRCR ", "atsATS ",
        "atvALT ", "aujBBR ", "avaAVR ", "avnAVN ", "awaAWA ", "aymAYM ", "azbAZB ", "azdNAH ", "aznNAH ",
        "azzNAH ", "badBAD0", "bahCPP ", "baiBML ", "bakBSH ", "balBLI ", "bamBMB ", "banBAN ", "barBAR ",
        "bbjBML ", "bbpBAD0", "bciBAU ", "bclBIK ", "bcqBCH ", "bcrATH ", "bdcBDC ", "bdyBDY ", "beaATH ",
        "bebBTI ", "bemBEM ", "berBBR ", "bewCPP ", "bflBAD0", "bfqBAD ", "bftBLT ", "bfuLAH ", "bfyBAG ",
        "bgcBGC ", "bgqBGQ ", "bgrQIN ", "bhbBHI ", "bhiBHI ", "bhkBIK ", "bhoBHO ", "bikBIK ", "binEDO ",
        "biuQIN ", "bjjBJJ ", "bjoBAD0", "bjsCPP ", "bjtBLN ", "bkoBML ", "blaBKF ", "bleBLN ", "blnBIK ",
        "bodTIB ", "bosBOS ", "bpdBAD0", "bplCPP ", "bpqCPP ", "bpyBPY ", "bqiLRC ", "bqkBAD0", "braBRI ",
        "brcCPP ", "breBRE ", "brhBRH ", "brxBRX ", "bskBSK ", "btbBTI ", "btkBTK ", "btoBIK ", "bugBUG ",
        "bumBTI ", "bweKRN ", "bxoCPP ", "bxpBTI ", "bxrRBU ", "bynBIL ", "bzjCPP ", "bzkCPP ", "caaMYN ",
        "cacMYN ", "cayCAY ", "cbgCBG ", "cblQIN ", "cclCPP ", "ccmCPP ", "ccoCCHN", "cebCEB ", "cekQIN ",
        "ceyQIN ", "cggCGG ", "chaCHA ", "cheCHE ", "chfMYN ", "chjCCHN", "chkCHK0", "chnCPP ", "choCHO ",
        "chqCCHN", "chrCHR ", "chuCSL ", "chvCHU ", "chyCHY ", "chzCCHN", "cjaCJA ", "cjmCJM ", "ckaQIN ",
        "cknQIN ", "cksCPP ", "cktCHK ", "ckzMYN ", "clcATH ", "cldSYR ", "cleCCHN", "cljQIN ", "cltQIN ",
        "cmiCMI ", "cmrQIN ", "cnbQIN ", "cnhQIN ", "cnkQIN ", "cnlCCHN", "cnrSRB ", "cntCCHN", "cnuBBR ",
        "cnwQIN ", "cobMYN ", "cooCOO ", "copCOP ", "coqATH ", "corCOR ", "cosCOS ", "cpaCCHN", "cpeCPP ",
        "cpfCPP ", "cpiCPP ", "cppCPP ", "creCRE ", "crhCRT ", "criCPP ", "crpCPP ", "crsCPP ", "csaCCHN",
        "csbCSB ", "cshQIN ", "csjQIN ", "csoCCHN", "csvQIN ", "csyQIN ", "ctcATH ", "ctdQIN ", "cteCCHN",
        "ctgCTG ", "cthQIN ", "ctlCCHN", "ctoCTO ", "ctsBIK ", "cttCTT ", "ctuMYN ", "cucCCHN", "cukCUK ",
        "cvnCCHN", "cztQIN ", "dagDAG ", "daoQIN ", "dapNIS ", "darDAR ", "daxDAX ", "dcrCPP ", "depCPP ",
        "dgoDGO ", "dgrATH ", "dhdMAW ", "dhgDHG ", "dinDNK ", "diqDIQ ", "divDIV ", "djeDJR ", "djkCPP ",
        "djrDJR0", "dngDUN ", "dnjDNJ ", "doiDGR ", "dsbLSB ", "dujDUJ ", "dwuDUJ ", "dwyDUJ ", "dyuJUL ",
        "dzoDZN ", "efiEFI ", "ekyKRN ", "empEMP ", "emyMYN ", "enfFNE ", "enhTNE ", "epoNTO ", "esuESU ",
        "etoBTI ", "eveEVN ", "evnEVK ", "eweEWE ", "ewoBTI ", "fabCPP ", "fanFAN0", "faoFOS ", "fblBIK ",
        "fijFJI ", "filPIL ", "fngCPP ", "fonFON ", "fpeCPP ", "frcFRC ", "frpFRP ", "fryFRI ", "fufFTA ",
        "fulFUL ", "furFRL ", "fuvFUV ", "gaaGAD ", "gacCPP ", "gagGAG ", "gbmGAW ", "gceATH ", "gcfCPP ",
        "gclCPP ", "gcrCPP ", "gezGEZ ", "ghaBBR ", "ghcIRT ", "ghkKRN ", "ghoBBR ", "gibCPP ", "gihGIH ",
        "gilGIL0", "gkpGKP ", "glaGAE ", "gldNAN ", "glgGAL ", "glkGLK ", "glvMNX ", "gnbQIN ", "gnnGNN ",
        "gogGOG ", "gonGON ", "goqCPP ", "goxBAD0", "gpeCPP ", "grnGUA ", "grrBBR ", "grtGRO ", "gruSOG ",
        "gswALS ", "gucGUC ", "gufGUF ", "gukGMZ ", "gulCPP ", "guzGUZ ", "gwiATH ", "gynCPP ", "haaATH ",
        "haiHAI0", "harHRI ", "hauHAU ", "hawHAW ", "haxHAI0", "hayHAY ", "hazHAZ ", "hcaCPP ", "hdnHAI0",
        "heiHEI ", "herHER ", "hilHIL ", "hltQIN ", "hmdHMD ", "hmnHMN ", "hmrQIN ", "hmzHMZ ", "hndHND ",
        "hneCHH ", "hnoHND ", "hocHO  ", "hoiATH ", "hojHAR ", "hraQIN ", "hsbUSB ", "hupATH ", "hurHUR ",
        "husMYN ", "hwcCPP ", "hywHYE ", "ibaIBA ", "ibbIBB ", "iboIBO ", "ibyIJO ", "icrCPP ", "idbCPP ",
        "idoIDO ", "igbEBI ", "ihbCPP ", "iiiYIM ", "ijcIJO ", "ijeIJO ", "ijnIJO ", "ijoIJO ", "ijsIJO ",
        "ikeINUK", "ileILE ", "iloILO ", "inaINA ", "ingATH ", "inhING ", "ipkIPK ", "iruIRU ", "itzMYN ",
        "ixlMYN ", "jacMYN ", "javJAV ", "jbeBBR ", "jbnBBR ", "jboJBO ", "jctJCT ", "jdtJDT ", "jgoBML ",
        "jkmKRN ", "jkpKRN ", "jvdCPP ", "kaaKRK ", "kalGRN ", "kamKMB ", "karKRN ", "kasKSH ", "kauKNR ",
        "kawKAW ", "kbcKBC ", "kbdKAB ", "kcnCPP ", "kdeKDE ", "kdrKRM ", "kdtKUY ", "kexKKN ", "kfaKOD ",
        "kfrKAC ", "kfxKUL ", "kfyKMN ", "kgfKGF ", "khaKSI ", "khbXBD ", "khtKHT ", "khwKHW ", "kikKIK ",
        "kinRUA ", "kirKIR ", "kiuKIU ", "kjbMYN ", "kjdKJD ", "kjhKHA ", "kjjKJJ ", "kjtKRN ", "kjzKJZ ",
        "kkzATH ", "klnKAL ", "kmbMBN ", "kmgKMG ", "kmvCPP ", "kmwKMO ", "kmzKMZ ", "knjMYN ", "koiKOP ",
        "kokKOK ", "komKOM ", "konKON0", "kosKOS ", "koyATH ", "kpeKPL ", "kpvKOZ ", "kpyKYK ", "kqsKIS ",
        "kqyKRT ", "krlKRL ", "kruKUU ", "kshKSH0", "kssKIS ", "ksuKSU ", "ktbKEB ", "ktuKON ", "ktwATH ",
        "kuaKUA ", "kumKUM ", "kurKUR ", "kuuATH ", "kuwBAD0", "kvlKRN ", "kvtKRN ", "kvuKRN ", "kvyKRN ",
        "kwkKWK ", "kwwCPP ", "kxcKMS ", "kxfKRN ", "kxkKRN ", "kxuKUI ", "lacMYN ", "ladJUD ", "latLAT ",
        "lbeLAK ", "lbjLDK ", "lblBIK ", "lefLEF ", "lezLEZ ", "lifLMB ", "lijLIJ ", "limLIM ", "linLIN ",
        "lirCPP ", "lisLIS ", "livLIV ", "liyBAD0", "ljpLJP ", "lkiLKI ", "lldLAD ", "lmnLAM ", "lmoLMO ",
        "lnaBAD0", "lnlBAD0", "lomLOM ", "louCPP ", "lpoLPO ", "lrcLRC ", "lrtCPP ", "ltzLTZ ", "luaLUA ",
        "lubLUB ", "lugLUG ", "luoLUO ", "lutLUT ", "luyLUH ", "luzLRC ", "lzzLAZ ", "madMAD ", "magMAG ",
        "mahMAH ", "maiMTH ", "makMKR ", "manMNK ", "maxCPP ", "mbfCPP ", "mboMBO ", "mcmCPP ", "mctBTI ",
        "mdfMOK ", "mdrMDR ", "mdyMLE ", "menMDE ", "merMER ", "mevMEV ", "mfaMFA ", "mfpCPP ", "mgaSGA ",
        "mhcMYN ", "mhrLMA ", "mhvARK ", "minMIN ", "mknCPP ", "mkuMNK ", "mkwMKW ", "mlgMLG ", "mltMTS ",
        "mncMCH ", "mnhBAD0", "mniMNI ", "mnsMAN ", "mnwMON ", "modCPP ", "mohMOH ", "molMOL ", "mopMYN ",
        "mosMOS ", "mpeMAJ ", "mrhQIN ", "mriMRI ", "mrjHMA ", "mscMNK ", "msiCPP ", "mtrMAW ", "mudCPP ",
        "musMUS ", "mvbATH ", "mveMAW ", "mwkMNK ", "mwlMWL ", "mwqQIN ", "mwrMAW ", "mwwMWW ", "mymMEN ",
        "mynMYN ", "myqMNK ", "myvERZ ", "mzbBBR ", "mznMZN ", "mzsCPP ", "nahNAH ", "napNAP ", "nauNAU ",
        "nazNAH ", "nblNDB ", "nchNAH ", "nciNAH ", "ncjNAH ", "nclNAH ", "ncxNAH ", "ndcNDC ", "ndeNDB ",
        "ndoNDG ", "ndsNDS ", "nefCPP ", "nepNEP ", "newNEW ", "ngaNGA ", "nglLMW ", "ngmCPP ", "ngoSXT ",
        "nguNAH ", "nhcNAH ", "nheNAH ", "nhgNAH ", "nhiNAH ", "nhkNAH ", "nhmNAH ", "nhnNAH ", "nhpNAH ",
        "nhqNAH ", "nhtNAH ", "nhvNAH ", "nhwNAH ", "nhxNAH ", "nhyNAH ", "nhzNAH ", "niuNIU ", "nivGIL ",
        "njtCPP ", "njzNIS ", "nkxIJO ", "nlaBML ", "nlvNAH ", "nnhBML ", "nnzBML ", "nodNTA ", "noeNOE ",
        "nogNOG ", "nopNOP ", "novNOV ", "nplNAH ", "nqoNKO ", "nskNAS ", "nsoNSO ", "nsuNAH ", "nueBAD0",
        "nukNUK ", "nuuBAD0", "nuzNAH ", "nweBML ", "nyaCHI ", "nymNYM ", "nynNKL ", "nzaNZA ", "ociOCI ",
        "ojiOJB ", "ojsOCR ", "okdIJO ", "okmKOH ", "okrIJO ", "oneONE ", "onoONO ", "onxCPP ", "oorCPP ",
        "ormORO ", "orrIJO ", "ossOSS ", "ouaBBR ", "pagPAG ", "pamPAM ", "pauPAU ", "pccPCC ", "pcdPCD ",
        "pcePLG ", "pckQIN ", "pcmCPP ", "pdcPDC ", "pduKRN ", "peaCPP ", "peyCPP ", "pgaCPP ", "phkPHK ",
        "pisCPP ", "pkhQIN ", "plgPLG0", "pliPAL ", "pllPLG ", "plnCPP ", "plpPAP ", "pmlCPP ", "pmsPMS ",
        "pmyCPP ", "pnbPNB ", "pocMYN ", "ponPON ", "povCPP ", "preCPP ", "proPRO ", "prsDRI ", "pubQIN ",
        "pusPAS ", "pwwKRN ", "quhQUH ", "qumMYN ", "quvMYN ", "quzQUZ ", "qviQVI ", "qwhQWH ", "qwtATH ",
        "rajRAJ ", "ralQIN ", "rarRAR ", "rbbPLG ", "rblBIK ", "rcfCPP ", "rejREJ ", "rhgRHG ", "riaRIA ",
        "ritRIT ", "rkiARK ", "rkwRKW ", "rmyRMY ", "rmzARK ", "rohRMS ", "romROY ", "ropCPP ", "rtcQIN ",
        "rtmRTM ", "rueRSY ", "runRUN ", "rupRUP ", "rwrMAW ", "sagSGO ", "sahYAK ", "samPAA ", "sanSAN ",
        "sasSAS ", "satSAT ", "scfCPP ", "schQIN ", "sciCPP ", "sckSAD ", "scnSCN ", "scoSCO ", "sdsBBR ",
        "seeSEE ", "sehSNA ", "sekATH ", "selSEL ", "sezQIN ", "sfmSFM ", "sgaSGA ", "sgsSGS ", "sgwCHG ",
        "shlQIN ", "shnSHN ", "shyBBR ", "sidSID ", "sinSNH ", "sizBBR ", "sjaSJA ", "sjdKSM ", "sjeSJE ",
        "sjoSIB ", "sjsBBR ", "sjuSJU ", "skrSRK ", "skwCPP ", "smaSSM ", "smeNSM ", "smjLSM ", "smnISM ",
        "smoSMO ", "smsSKS ", "smtQIN ", "snaSNA0", "sndSND ", "snkSNK ", "somSML ", "sopSOP ", "sotSOT ",
        "srdSRD ", "srmCPP ", "srnCPP ", "srrSRR ", "srsATH ", "sswSWZ ", "staCPP ", "stqSTQ ", "strSTR ",
        "stvSIG ", "sukSUK ", "sunSUN ", "suqSUR ", "svaSVA ", "svcCPP ", "swbCMR ", "swnBBR ", "swvMAW ",
        "sxuSXU ", "sylSYL ", "szlSZL ", "taaATH ", "tabTAB ", "tahTHT ", "taqBBR ", "tasCPP ", "tatTAT ",
        "tauATH ", "tbvTBV ", "tcbATH ", "tceATH ", "tchCPP ", "tcpQIN ", "tcsCPP ", "tcyTUL ", "tczQIN ",
        "tdcTDC ", "tddTDD ", "temTMN ", "tetTET ", "tezBBR ", "tfnATH ", "tghCPP ", "tgjNIS ", "tgkTAJ ",
        "tglTGL ", "tgxATH ", "thpTHP ", "thtATH ", "thvBBR ", "thzBBR ", "tiaBBR ", "tigTGR ", "tirTGY ",
        "tivTIV ", "tjlTJL ", "tjoBBR ", "tliTLI ", "tlyTLY ", "tmgCPP ", "tmhBBR ", "todTOD0", "toiTNG ",
        "tojMYN ", "tolATH ", "tonTGN ", "torBAD0", "trfCPP ", "tsjTSJ ", "tsnTNA ", "tsoTSG ", "ttcMYN ",
        "ttmATH ", "ttqBBR ", "tukTKM ", "tumTUM ", "tusTUS ", "tuuATH ", "tvlTVL ", "tvyCPP ", "txcATH ",
        "tyvTUV ", "tyzTYZ ", "tzhMYN ", "tzjMYN ", "ublBIK ", "udiUDI ", "udmUDM ", "uigUYG ", "ulnCPP ",
        "umbUMB ", "unrMUN ", "uspMYN ", "vapQIN ", "vecVEC ", "venVEN ", "vicCPP ", "vkpCPP ", "vlsFLE ",
        "vmwMAK ", "volVOL ", "vroVRO ", "warWAR ", "wblWBL ", "wbmWA  ", "wbrWAG ", "wciWCI ", "wdtWDT ",
        "weaKRN ", "wesCPP ", "weuQIN ", "wlcCMR ", "wleSIG ", "wlkATH ", "wlnWLN ", "wniCMR ", "wolWLF ",
        "wryMAW ", "wtmWTM ", "wynWYN ", "xanSEK ", "xhoXHS ", "xjbXJB ", "xkfXKF ", "xmgBML ", "xmmCPP ",
        "xnjSXT ", "xnqSXT ", "xogXOG ", "xpeXPE ", "xstSIG ", "xubXUB ", "xujXUJ ", "xupATH ", "yajBAD0",
        "yaoYAO ", "yapYAP ", "ybbBML ", "ycrCPP ", "ygpYGP ", "yidJII ", "ynaYNA ", "yorYBA ", "yuaMYN ",
        "yufYUF ", "ywqYWQ ", "zdjCMR ", "zeaZEA ", "zenBBR ", "zhaZHA ", "zmzBAD0", "zneZND ", "zomQIN ",
        "zulZUL ", "zumLRC ", "zypQIN ", "zzaZZA ",
    },
    0};

typedef char LanguageIso639RecordsSizeCheck[(sizeof(language_iso639_records) == 6203u) ? 1 : -1];

static int lookup_iso639_language_tag(const char *language, uint32_t *out_tag)
{
    uint32_t lower = 0u;
    uint32_t upper = (uint32_t)((sizeof(language_iso639_records) - 1u) / 7u);

    while (lower < upper) {
        uint32_t middle = lower + (upper - lower) / 2u;
        const char *record = language_iso639_records.rows[middle];
        int comparison = 0;
        uint32_t index;

        for (index = 0u; index < 3u; ++index) {
            if (language[index] < record[index]) {
                comparison = -1;
                break;
            }
            if (language[index] > record[index]) {
                comparison = 1;
                break;
            }
        }
        if (comparison < 0) {
            upper = middle;
        } else if (comparison > 0) {
            lower = middle + 1u;
        } else {
            *out_tag = pack_language_tag(record[3], record[4], record[5], record[6]);
            return 1;
        }
    }
    return 0;
}

FontEngineStatus font_engine_language_to_opentype_tag(const char *language, uint32_t length,
                                                             uint32_t *out_tag)
{
    static const struct {
        char language2[3];
        char language3[4];
        char tag[3];
    } mappings[] = {{"af", "afr", "AFK"}, {"ar", "ara", "ARA"}, {"az", "aze", "AZE"}, {"be", "bel", "BEL"},
                    {"bg", "bul", "BGR"}, {"bn", "ben", "BEN"}, {"ca", "cat", "CAT"}, {"cs", "ces", "CSY"},
                    {"da", "dan", "DAN"}, {"de", "deu", "DEU"}, {"el", "ell", "ELL"}, {"en", "eng", "ENG"},
                    {"es", "spa", "ESP"}, {"et", "est", "ETI"}, {"eu", "eus", "EUQ"}, {"fa", "fas", "FAR"},
                    {"fi", "fin", "FIN"}, {"fr", "fra", "FRA"}, {"gu", "guj", "GUJ"}, {"he", "heb", "IWR"},
                    {"hi", "hin", "HIN"}, {"hr", "hrv", "HRV"}, {"hu", "hun", "HUN"}, {"hy", "hye", "HYE"},
                    {"id", "ind", "IND"}, {"is", "isl", "ISL"}, {"it", "ita", "ITA"}, {"ja", "jpn", "JAN"},
                    {"ka", "kat", "KAT"}, {"kk", "kaz", "KAZ"}, {"km", "khm", "KHM"}, {"kn", "kan", "KAN"},
                    {"ko", "kor", "KOR"}, {"lo", "lao", "LAO"}, {"lt", "lit", "LTH"}, {"lv", "lav", "LVI"},
                    {"mk", "mkd", "MKD"}, {"ml", "mal", "MAL"}, {"mn", "mon", "MNG"}, {"mr", "mar", "MAR"},
                    {"ms", "msa", "MLY"}, {"my", "mya", "BRM"}, {"nb", "nob", "NOR"}, {"nl", "nld", "NLD"},
                    {"nn", "nno", "NYN"}, {"no", "nor", "NOR"}, {"or", "ori", "ORI"}, {"pa", "pan", "PAN"},
                    {"pl", "pol", "PLK"}, {"pt", "por", "PTG"}, {"ro", "ron", "ROM"}, {"ru", "rus", "RUS"},
                    {"sk", "slk", "SKY"}, {"sl", "slv", "SLV"}, {"sq", "sqi", "SQI"}, {"sr", "srp", "SRB"},
                    {"sv", "swe", "SVE"}, {"sw", "swa", "SWK"}, {"ta", "tam", "TAM"}, {"te", "tel", "TEL"},
                    {"th", "tha", "THA"}, {"tr", "tur", "TRK"}, {"uk", "ukr", "UKR"}, {"ur", "urd", "URD"},
                    {"uz", "uzb", "UZB"}, {"vi", "vie", "VIT"}, {"cy", "cym", "WEL"}};
    uint32_t primary_length, index;
    char primary[9];
    char chinese_region[3];
    int chinese_traditional;
    if (language == 0 || out_tag == 0 || length == 0u || length > 63u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (!parse_bcp47_primary(language, length, primary, &primary_length, &chinese_traditional,
                             chinese_region))
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (primary_length == 0u)
        return FONT_ENGINE_NOT_FOUND;
    if (primary_length == 2u && primary[0] == 'z' && primary[1] == 'h') {
        if (chinese_region[0] == 'h' && chinese_region[1] == 'k')
            *out_tag = pack_language_tag('Z', 'H', 'H', ' ');
        else if (chinese_region[0] == 'm' && chinese_region[1] == 'o')
            *out_tag = pack_language_tag('Z', 'H', 'T', 'M');
        else
            *out_tag = pack_language_tag('Z', 'H', chinese_traditional != 0 ? 'T' : 'S', ' ');
        return FONT_ENGINE_OK;
    }
    if (primary_length != 2u && primary_length != 3u)
        return FONT_ENGINE_NOT_FOUND;
    for (index = 0u; index < (uint32_t)(sizeof(mappings) / sizeof(mappings[0])); ++index) {
        const char *mapping_language =
            primary_length == 2u ? mappings[index].language2 : mappings[index].language3;
        if (mapping_language[0] == primary[0] && mapping_language[1] == primary[1] &&
            (primary_length == 2u || mapping_language[2] == primary[2])) {
            *out_tag = pack_language_tag(mappings[index].tag[0], mappings[index].tag[1],
                                         mappings[index].tag[2], ' ');
            return FONT_ENGINE_OK;
        }
    }
    if (primary_length == 2u) {
        char iso639_3[4];
        if (font_engine_iso639_1_to_3(primary, iso639_3) && lookup_iso639_language_tag(iso639_3, out_tag))
            return FONT_ENGINE_OK;
    }
    if (primary_length == 3u && lookup_iso639_language_tag(primary, out_tag))
        return FONT_ENGINE_OK;
    return FONT_ENGINE_NOT_FOUND;
}

static FontEngineStatus validate_language_system_tag(uint32_t tag)
{
    uint32_t shift;
    if (tag == 0u)
        return FONT_ENGINE_OK;
    if (tag == 0x44464c54u || tag == 0x64666c74u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    for (shift = 0u; shift < 32u; shift += 8u) {
        uint32_t character = (tag >> (24u - shift)) & 0xffu;
        if (character < 0x20u || character > 0x7eu)
            return FONT_ENGINE_INVALID_ARGUMENT;
    }
    return FONT_ENGINE_OK;
}

FontEngineStatus font_engine_language_from_shape_request(const FontEngineShapeRequest *request,
                                                                uint32_t *out_tag, int *out_requested)
{
    uint32_t legacy_size, flags, tag;
    FontEngineStatus status;
    if (request == 0 || out_tag == 0 || out_requested == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    legacy_size = (uint32_t)offsetof(FontEngineShapeRequest, language_system_tag_flags);
    if (request->struct_size < legacy_size ||
        (request->struct_size > legacy_size &&
         request->struct_size < (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE))
        return FONT_ENGINE_INVALID_ARGUMENT;
    *out_tag = 0u;
    *out_requested = request->language_length != 0u;
    flags = 0u;
    tag = 0u;
    if (request->struct_size >= (uint32_t)FONT_ENGINE_SHAPE_LANGUAGE_SIZE) {
        flags = request->language_system_tag_flags;
        tag = request->language_system_tag;
    }
    if ((flags & ~FONT_ENGINE_SHAPE_HAS_LANGUAGE_SYSTEM_TAG) != 0u)
        return FONT_ENGINE_INVALID_ARGUMENT;
    if (flags != 0u) {
        status = validate_language_system_tag(tag);
        if (status != FONT_ENGINE_OK)
            return status;
        *out_tag = tag;
        *out_requested = 1;
        return FONT_ENGINE_OK;
    }
    if (request->language_length == 0u)
        return FONT_ENGINE_OK;
    if (request->language_utf8 == 0)
        return FONT_ENGINE_INVALID_ARGUMENT;
    status =
        font_engine_language_to_opentype_tag(request->language_utf8, request->language_length, out_tag);
    if (status == FONT_ENGINE_NOT_FOUND) {
        *out_tag = 0u;
        return FONT_ENGINE_OK;
    }
    return status;
}
