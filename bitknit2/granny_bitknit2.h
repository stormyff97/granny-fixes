/* SPDX-FileCopyrightText: 2026 Francesco
 *
 * SPDX-License-Identifier: MIT */

/** \file
 * BitKnit2: la compressione dei file Granny introdotta con Granny 2.11 (formato di sezione 4).
 * La libreria Granny 2.9.12 non la conosce. Il decodificatore e' quello open source di pybg3
 * (Mackenzie Straight, licenza MIT, vedi granny_bitknit2.cpp), riscritto senza eccezioni e con
 * tutti gli accessi controllati.
 *
 * Il file compresso viene ESPANSO in un file Granny equivalente senza compressione, con gli
 * stessi byte decompressi di ogni sezione e le stesse tabelle di fixup e di marshalling: Granny
 * 2.9.12 lo legge poi con il suo codice, senza modifiche. Il sorgente di Granny resta intatto.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/** Formati di compressione delle sezioni (granny_compression_type, esteso con i formati 2.10+). */
enum {
  GRANNY_BLENDER_NO_COMPRESSION = 0,
  GRANNY_BLENDER_OODLE0 = 1,
  GRANNY_BLENDER_OODLE1 = 2,
  GRANNY_BLENDER_BITKNIT1 = 3,
  GRANNY_BLENDER_BITKNIT2 = 4,
};

/**
 * Decomprime un flusso BitKnit2 (inizia con la parola magica 0x75B1) in esattamente
 * \a dst_len byte. Restituisce false con \a r_error se il flusso non e' valido, se non produce
 * esattamente \a dst_len byte o se non termina esattamente alla fine di \a src_len.
 */
bool granny_bitknit2_decompress(
    const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len, std::string &r_error);

/** Esito dell'espansione di un file. */
struct GrannyBitknit2Expansion {
  /** Il file aveva sezioni BitKnit2 ed e' stato espanso. */
  bool expanded = false;
  /** Formato di compressione originale di ogni sezione (utile a chi riscrive il file: Granny
   * 2.9 non sa comprimere in BitKnit2, per esempio quelle sezioni si possono riscrivere in Oodle1). */
  std::vector<uint32_t> original_formats;
};

/**
 * Se il file \a data ha sezioni BitKnit2, scrive in \a r_out il file equivalente senza
 * compressione BitKnit (le altre sezioni restano com'erano) e restituisce true con
 * \a r_info.expanded. Se non ne ha, restituisce true senza toccare \a r_out. Restituisce false
 * con \a r_error se il file non e' leggibile o usa BitKnit1 (formato 3, non supportato).
 */
bool granny_bitknit2_expand_file(const uint8_t *data,
                                 size_t size,
                                 std::vector<uint8_t> &r_out,
                                 GrannyBitknit2Expansion &r_info,
                                 std::string &r_error);
