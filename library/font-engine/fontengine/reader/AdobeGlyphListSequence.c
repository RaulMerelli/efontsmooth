/*
 * Copyright 2002-2019 Adobe (www.adobe.com).
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 *
 * Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * Neither the name of Adobe nor the names of its contributors may be used to
 * endorse or promote products derived from this software without specific prior
 * written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * Data source: Adobe Glyph List 2.0, glyphlist.txt, repository
 * github.com/adobe-type-tools/agl-aglfn
 */
#include "fontengine/reader/AdobeGlyphListSequence.h"

#include <string.h>

typedef struct AdobeGlyphSequence {
    const char *name;
    uint32_t count;
    uint32_t scalars[4];
} AdobeGlyphSequence;

static const AdobeGlyphSequence adobe_glyph_sequences[] = {
    /* clang-format off */
    {"dalethatafpatah", 2u, {0x05D3u, 0x05B2u, 0x0000u, 0x0000u}}, {"dalethatafpatahhebrew", 2u, {0x05D3u, 0x05B2u, 0x0000u, 0x0000u}}, {"dalethatafsegol", 2u, {0x05D3u, 0x05B1u, 0x0000u, 0x0000u}}, {"dalethatafsegolhebrew", 2u, {0x05D3u, 0x05B1u, 0x0000u, 0x0000u}}, {"dalethiriq", 2u, {0x05D3u, 0x05B4u, 0x0000u, 0x0000u}}, {"dalethiriqhebrew", 2u, {0x05D3u, 0x05B4u, 0x0000u, 0x0000u}},
    {"daletholam", 2u, {0x05D3u, 0x05B9u, 0x0000u, 0x0000u}}, {"daletholamhebrew", 2u, {0x05D3u, 0x05B9u, 0x0000u, 0x0000u}}, {"daletpatah", 2u, {0x05D3u, 0x05B7u, 0x0000u, 0x0000u}}, {"daletpatahhebrew", 2u, {0x05D3u, 0x05B7u, 0x0000u, 0x0000u}}, {"daletqamats", 2u, {0x05D3u, 0x05B8u, 0x0000u, 0x0000u}}, {"daletqamatshebrew", 2u, {0x05D3u, 0x05B8u, 0x0000u, 0x0000u}},
    {"daletqubuts", 2u, {0x05D3u, 0x05BBu, 0x0000u, 0x0000u}}, {"daletqubutshebrew", 2u, {0x05D3u, 0x05BBu, 0x0000u, 0x0000u}}, {"daletsegol", 2u, {0x05D3u, 0x05B6u, 0x0000u, 0x0000u}}, {"daletsegolhebrew", 2u, {0x05D3u, 0x05B6u, 0x0000u, 0x0000u}}, {"daletsheva", 2u, {0x05D3u, 0x05B0u, 0x0000u, 0x0000u}}, {"daletshevahebrew", 2u, {0x05D3u, 0x05B0u, 0x0000u, 0x0000u}},
    {"dalettsere", 2u, {0x05D3u, 0x05B5u, 0x0000u, 0x0000u}}, {"dalettserehebrew", 2u, {0x05D3u, 0x05B5u, 0x0000u, 0x0000u}}, {"finalkafqamats", 2u, {0x05DAu, 0x05B8u, 0x0000u, 0x0000u}}, {"finalkafqamatshebrew", 2u, {0x05DAu, 0x05B8u, 0x0000u, 0x0000u}}, {"finalkafsheva", 2u, {0x05DAu, 0x05B0u, 0x0000u, 0x0000u}}, {"finalkafshevahebrew", 2u, {0x05DAu, 0x05B0u, 0x0000u, 0x0000u}},
    {"hamzadammaarabic", 2u, {0x0621u, 0x064Fu, 0x0000u, 0x0000u}}, {"hamzadammatanarabic", 2u, {0x0621u, 0x064Cu, 0x0000u, 0x0000u}}, {"hamzafathaarabic", 2u, {0x0621u, 0x064Eu, 0x0000u, 0x0000u}}, {"hamzafathatanarabic", 2u, {0x0621u, 0x064Bu, 0x0000u, 0x0000u}}, {"hamzalowkasraarabic", 2u, {0x0621u, 0x0650u, 0x0000u, 0x0000u}}, {"hamzalowkasratanarabic", 2u, {0x0621u, 0x064Du, 0x0000u, 0x0000u}},
    {"hamzasukunarabic", 2u, {0x0621u, 0x0652u, 0x0000u, 0x0000u}}, {"lamedholam", 2u, {0x05DCu, 0x05B9u, 0x0000u, 0x0000u}}, {"lamedholamdagesh", 3u, {0x05DCu, 0x05B9u, 0x05BCu, 0x0000u}}, {"lamedholamdageshhebrew", 3u, {0x05DCu, 0x05B9u, 0x05BCu, 0x0000u}}, {"lamedholamhebrew", 2u, {0x05DCu, 0x05B9u, 0x0000u, 0x0000u}}, {"lammeemjeeminitialarabic", 3u, {0xFEDFu, 0xFEE4u, 0xFEA0u, 0x0000u}},
    {"lammeemkhahinitialarabic", 3u, {0xFEDFu, 0xFEE4u, 0xFEA8u, 0x0000u}}, {"noonhehinitialarabic", 2u, {0xFEE7u, 0xFEECu, 0x0000u, 0x0000u}}, {"qofhatafpatah", 2u, {0x05E7u, 0x05B2u, 0x0000u, 0x0000u}}, {"qofhatafpatahhebrew", 2u, {0x05E7u, 0x05B2u, 0x0000u, 0x0000u}}, {"qofhatafsegol", 2u, {0x05E7u, 0x05B1u, 0x0000u, 0x0000u}}, {"qofhatafsegolhebrew", 2u, {0x05E7u, 0x05B1u, 0x0000u, 0x0000u}},
    {"qofhiriq", 2u, {0x05E7u, 0x05B4u, 0x0000u, 0x0000u}}, {"qofhiriqhebrew", 2u, {0x05E7u, 0x05B4u, 0x0000u, 0x0000u}}, {"qofholam", 2u, {0x05E7u, 0x05B9u, 0x0000u, 0x0000u}}, {"qofholamhebrew", 2u, {0x05E7u, 0x05B9u, 0x0000u, 0x0000u}}, {"qofpatah", 2u, {0x05E7u, 0x05B7u, 0x0000u, 0x0000u}}, {"qofpatahhebrew", 2u, {0x05E7u, 0x05B7u, 0x0000u, 0x0000u}},
    {"qofqamats", 2u, {0x05E7u, 0x05B8u, 0x0000u, 0x0000u}}, {"qofqamatshebrew", 2u, {0x05E7u, 0x05B8u, 0x0000u, 0x0000u}}, {"qofqubuts", 2u, {0x05E7u, 0x05BBu, 0x0000u, 0x0000u}}, {"qofqubutshebrew", 2u, {0x05E7u, 0x05BBu, 0x0000u, 0x0000u}}, {"qofsegol", 2u, {0x05E7u, 0x05B6u, 0x0000u, 0x0000u}}, {"qofsegolhebrew", 2u, {0x05E7u, 0x05B6u, 0x0000u, 0x0000u}},
    {"qofsheva", 2u, {0x05E7u, 0x05B0u, 0x0000u, 0x0000u}}, {"qofshevahebrew", 2u, {0x05E7u, 0x05B0u, 0x0000u, 0x0000u}}, {"qoftsere", 2u, {0x05E7u, 0x05B5u, 0x0000u, 0x0000u}}, {"qoftserehebrew", 2u, {0x05E7u, 0x05B5u, 0x0000u, 0x0000u}}, {"rehyehaleflamarabic", 4u, {0x0631u, 0xFEF3u, 0xFE8Eu, 0x0644u}}, {"reshhatafpatah", 2u, {0x05E8u, 0x05B2u, 0x0000u, 0x0000u}},
    {"reshhatafpatahhebrew", 2u, {0x05E8u, 0x05B2u, 0x0000u, 0x0000u}}, {"reshhatafsegol", 2u, {0x05E8u, 0x05B1u, 0x0000u, 0x0000u}}, {"reshhatafsegolhebrew", 2u, {0x05E8u, 0x05B1u, 0x0000u, 0x0000u}}, {"reshhiriq", 2u, {0x05E8u, 0x05B4u, 0x0000u, 0x0000u}}, {"reshhiriqhebrew", 2u, {0x05E8u, 0x05B4u, 0x0000u, 0x0000u}}, {"reshholam", 2u, {0x05E8u, 0x05B9u, 0x0000u, 0x0000u}},
    {"reshholamhebrew", 2u, {0x05E8u, 0x05B9u, 0x0000u, 0x0000u}}, {"reshpatah", 2u, {0x05E8u, 0x05B7u, 0x0000u, 0x0000u}}, {"reshpatahhebrew", 2u, {0x05E8u, 0x05B7u, 0x0000u, 0x0000u}}, {"reshqamats", 2u, {0x05E8u, 0x05B8u, 0x0000u, 0x0000u}}, {"reshqamatshebrew", 2u, {0x05E8u, 0x05B8u, 0x0000u, 0x0000u}}, {"reshqubuts", 2u, {0x05E8u, 0x05BBu, 0x0000u, 0x0000u}},
    {"reshqubutshebrew", 2u, {0x05E8u, 0x05BBu, 0x0000u, 0x0000u}}, {"reshsegol", 2u, {0x05E8u, 0x05B6u, 0x0000u, 0x0000u}}, {"reshsegolhebrew", 2u, {0x05E8u, 0x05B6u, 0x0000u, 0x0000u}}, {"reshsheva", 2u, {0x05E8u, 0x05B0u, 0x0000u, 0x0000u}}, {"reshshevahebrew", 2u, {0x05E8u, 0x05B0u, 0x0000u, 0x0000u}}, {"reshtsere", 2u, {0x05E8u, 0x05B5u, 0x0000u, 0x0000u}},
    {"reshtserehebrew", 2u, {0x05E8u, 0x05B5u, 0x0000u, 0x0000u}}, {"shaddafathatanarabic", 2u, {0x0651u, 0x064Bu, 0x0000u, 0x0000u}}, {"tchehmeeminitialarabic", 2u, {0xFB7Cu, 0xFEE4u, 0x0000u, 0x0000u}},
    /* clang-format on */
};

uint32_t fe_postscript_agl_sequence(const unsigned char *name, uint32_t length, uint32_t *out_scalars,
                                     uint32_t scalar_capacity)
{
    uint32_t low = 0u, high = (uint32_t)(sizeof(adobe_glyph_sequences) / sizeof(adobe_glyph_sequences[0]));
    if (name == 0 || length == 0u || out_scalars == 0)
        return 0u;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u, index;
        const char *candidate = adobe_glyph_sequences[middle].name;
        size_t candidate_length = strlen(candidate);
        size_t compare_length = candidate_length < length ? candidate_length : length;
        int comparison = memcmp(name, candidate, compare_length);
        if (comparison == 0)
            comparison = length < candidate_length ? -1 : length > candidate_length ? 1 : 0;
        if (comparison < 0)
            high = middle;
        else if (comparison > 0)
            low = middle + 1u;
        else {
            if (adobe_glyph_sequences[middle].count > scalar_capacity)
                return 0u;
            for (index = 0u; index < adobe_glyph_sequences[middle].count; ++index)
                out_scalars[index] = adobe_glyph_sequences[middle].scalars[index];
            return adobe_glyph_sequences[middle].count;
        }
    }
    return 0u;
}
