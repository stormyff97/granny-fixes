/* SPDX-FileCopyrightText: 2026 Francesco
 *
 * SPDX-License-Identifier: MIT */

/** \file
 * Decodificatore BitKnit2 ed espansione dei file Granny compressi con BitKnit2.
 *
 * Il decodificatore deriva da `rans.h` di pybg3:
 *
 *   pybg3
 *   Copyright (C) 2024 Mackenzie Straight.
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a copy
 *   of this software and associated documentation files (the "Software"), to deal
 *   in the Software without restriction, including without limitation the rights
 *   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *   copies of the Software, and to permit persons to whom the Software is
 *   furnished to do so, subject to the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included in
 *   all copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *   SOFTWARE.
 *
 * Riferimenti del formato: https://github.com/eiz/libbg3/blob/main/docs/bitknit2.txt,
 * F. Giesen, "A very brief BitKnit retrospective" e "Repeated match offsets in BitKnit".
 *
 * Differenze rispetto all'originale, senza cambiare il formato decodificato:
 *  - nessuna eccezione: ogni lettura fuori dal flusso imposta un errore e ferma la decodifica;
 *  - il modello dei comandi si sceglie con la posizione nell'uscita (offset mod 4) invece che
 *    con l'indirizzo del puntatore: coincidono per un buffer allineato a 4, come quelli di Granny;
 *  - le parole a 16 bit si leggono in little endian in modo esplicito.
 */

#include "granny_bitknit2.h"

#include <algorithm>
#include <array>
#include <cstring>

/* Namespace con nome invece che anonimo: le unity build (per esempio quelle di Unreal Engine)
 * uniscono piu' .cpp nella stessa unita' di traduzione, e nomi come Crc32, rd32 o align4
 * potrebbero scontrarsi con quelli di altri file. */
namespace granny_bitknit2_detail {

/* ------------------------------------------------------------------------------------------ */
/* rANS (pybg3) */

/** Pila di parole a 16 bit letta dall'inizio verso la fine. */
struct WordStream {
  const uint8_t *begin = nullptr;
  size_t count = 0;
  size_t cur = 0;
  bool error = false;

  uint16_t peek() const
  {
    if (cur >= count) {
      return 0;
    }
    return uint16_t(begin[cur * 2] | (begin[cur * 2 + 1] << 8));
  }
  uint16_t pop()
  {
    if (cur >= count) {
      error = true;
      return 0;
    }
    const uint16_t w = peek();
    cur++;
    return w;
  }
  bool at_end() const
  {
    return cur >= count;
  }
};

template<size_t VocabSize, size_t FrequencyBits, size_t LookupBits> struct FrequencyTable {
  static constexpr size_t frequency_bits = FrequencyBits;
  static constexpr size_t lookup_shift = FrequencyBits - LookupBits;
  std::array<uint16_t, VocabSize + 1> sums;
  std::array<uint16_t, (size_t(1) << LookupBits)> lookup;

  size_t find_symbol(size_t code) const
  {
    size_t sym = lookup[code >> lookup_shift];
    while (sym + 1 < VocabSize && code >= sums[sym + 1]) {
      sym++;
    }
    return sym;
  }
  void finish_update()
  {
    size_t code = 0, sym = 0, next = sums[1];
    while (code < (size_t(1) << FrequencyBits)) {
      if (code < next) {
        lookup[code >> lookup_shift] = uint16_t(sym);
        code += size_t(1) << lookup_shift;
      }
      else {
        sym++;
        if (sym >= VocabSize) {
          break;
        }
        next = sums[sym + 1];
      }
    }
  }
  uint16_t frequency(size_t symbol) const
  {
    return uint16_t(sums[symbol + 1] - sums[symbol]);
  }
  uint16_t sum_below(size_t symbol) const
  {
    return sums[symbol];
  }
};

template<int AdaptationInterval,
         size_t VocabSize,
         size_t NumMinProbableSymbols,
         size_t FrequencyBits,
         size_t LookupBits>
struct AdaptiveModel {
  using Cdf = FrequencyTable<VocabSize, FrequencyBits, LookupBits>;
  static constexpr size_t num_equiprobable_symbols = VocabSize - NumMinProbableSymbols;
  static constexpr uint16_t total_sum = uint16_t(1u << FrequencyBits);
  static constexpr uint16_t frequency_incr = uint16_t((total_sum - VocabSize) /
                                                      AdaptationInterval);
  static constexpr uint16_t last_frequency_incr = uint16_t(
      1 + total_sum - VocabSize - frequency_incr * AdaptationInterval);

  Cdf cdf;
  std::array<uint16_t, VocabSize> frequency_accumulator;
  int adaptation_counter = 0;

  AdaptiveModel()
  {
    for (size_t i = 0; i < num_equiprobable_symbols; ++i) {
      cdf.sums[i] = uint16_t((total_sum - NumMinProbableSymbols) * i / num_equiprobable_symbols);
    }
    for (size_t i = num_equiprobable_symbols; i <= VocabSize; ++i) {
      cdf.sums[i] = uint16_t(total_sum - VocabSize + i);
    }
    for (size_t i = 0; i < VocabSize; ++i) {
      frequency_accumulator[i] = 1;
    }
    cdf.finish_update();
  }

  void observe_symbol(size_t symbol)
  {
    frequency_accumulator[symbol] = uint16_t(frequency_accumulator[symbol] + frequency_incr);
    adaptation_counter = (adaptation_counter + 1) % AdaptationInterval;
    if (adaptation_counter == 0) {
      frequency_accumulator[symbol] = uint16_t(frequency_accumulator[symbol] +
                                               last_frequency_incr);
      /* Stessa aritmetica dell'originale: somma a 32 bit senza segno, risultato troncato a 16
       * bit (equivale alla media con arrotondamento verso il basso). */
      uint32_t sum = 0;
      for (size_t i = 1; i <= VocabSize; ++i) {
        sum += frequency_accumulator[i - 1];
        cdf.sums[i] = uint16_t(cdf.sums[i] + uint32_t(sum - uint32_t(cdf.sums[i])) / 2u);
        frequency_accumulator[i - 1] = 1;
      }
      cdf.finish_update();
    }
  }
};

struct RansState {
  static constexpr uint32_t refill_threshold = 1u << 16;
  uint32_t bits = refill_threshold;

  void maybe_refill(WordStream &stream)
  {
    if (bits < refill_threshold) {
      bits = (bits << 16) | stream.pop();
    }
  }
  uint32_t pop_bits(WordStream &stream, int nbits)
  {
    const uint32_t sym = bits & ((1u << nbits) - 1u);
    bits >>= nbits;
    maybe_refill(stream);
    return sym;
  }
  template<typename CdfT> uint32_t pop_cdf(WordStream &stream, const CdfT &cdf)
  {
    const size_t code = bits & ((1u << CdfT::frequency_bits) - 1u);
    const size_t sym = cdf.find_symbol(code);
    const uint32_t freq = cdf.frequency(sym);
    bits = (bits >> CdfT::frequency_bits) * freq + uint32_t(code) - cdf.sum_below(sym);
    maybe_refill(stream);
    return uint32_t(sym);
  }
};

/** Cache LRU degli offset di copia (8 voci, ordine in un registro a gruppi di 4 bit). */
struct OffsetCache {
  std::array<uint32_t, 8> entries;
  uint32_t entry_order = 0x76543210;

  OffsetCache()
  {
    entries.fill(1);
  }
  void insert(uint32_t value)
  {
    entries[entry_order >> 28] = entries[(entry_order >> 24) & 15];
    entries[(entry_order >> 24) & 15] = value;
  }
  uint32_t hit(uint32_t index)
  {
    const uint32_t slot = (entry_order >> (index * 4)) & 15;
    const uint32_t rotate_mask = (16u << (index * 4)) - 1;
    const uint32_t rotated_order = ((entry_order << 4) | slot) & rotate_mask;
    entry_order = (entry_order & ~rotate_mask) | rotated_order;
    return entries[slot];
  }
};

constexpr uint16_t BITKNIT2_MAGIC = 0x75B1;

class Bitknit2Decoder {
 public:
  Bitknit2Decoder(uint8_t *dst, size_t dst_len) : dst_(dst), dst_len_(dst_len) {}

  bool decode(const uint8_t *src, size_t src_len, std::string &r_error)
  {
    stream_.begin = src;
    stream_.count = src_len / 2;
    stream_.cur = 0;
    if (stream_.at_end() || stream_.peek() != BITKNIT2_MAGIC) {
      r_error = "flusso BitKnit2 senza la parola magica 0x75B1";
      return false;
    }
    stream_.pop();
    size_t pos = 0;
    while (pos < dst_len_) {
      if (stream_.at_end()) {
        r_error = "flusso BitKnit2 terminato prima di " + std::to_string(dst_len_) + " byte";
        return false;
      }
      if (!decode_quantum(pos, r_error)) {
        return false;
      }
    }
    if (pos != dst_len_) {
      r_error = "flusso BitKnit2 oltre la dimensione attesa";
      return false;
    }
    return true;
  }

  /** Parole a 16 bit del flusso non lette. */
  size_t remaining_words() const
  {
    return stream_.count - stream_.cur;
  }

 private:
  uint32_t pop_bits(int nbits, RansState &s1, RansState &s2)
  {
    const uint32_t r = s1.pop_bits(stream_, nbits);
    std::swap(s1, s2);
    return r;
  }
  template<typename Model> uint32_t pop_model(Model &model, RansState &s1, RansState &s2)
  {
    const uint32_t r = s1.pop_cdf(stream_, model.cdf);
    model.observe_symbol(r);
    std::swap(s1, s2);
    return r;
  }

  void decode_initial_state(RansState &s1, RansState &s2)
  {
    const uint16_t init_0 = stream_.pop(), init_1 = stream_.pop();
    RansState merged;
    merged.bits = (uint32_t(init_0) << 16) | init_1;
    const uint32_t split_point = merged.pop_bits(stream_, 4);
    s1.bits = merged.bits >> split_point;
    s1.maybe_refill(stream_);
    s2.bits = (merged.bits << 16) | stream_.pop();
    s2.bits = s2.bits & ((1u << (16 + split_point)) - 1u);
    s2.bits |= 1u << (16 + split_point);
  }

  bool decode_quantum(size_t &pos, std::string &r_error)
  {
    const size_t boundary = std::min(dst_len_, (pos & ~size_t(0xFFFF)) + 0x10000);
    /* Una parola nulla all'inizio del quanto = dati non compressi. */
    if (stream_.peek() == 0) {
      stream_.pop();
      const size_t copy_len = std::min((stream_.count - stream_.cur) * 2, boundary - pos);
      std::memcpy(dst_ + pos, stream_.begin + stream_.cur * 2, copy_len);
      pos += copy_len;
      stream_.cur += copy_len / 2;
      return true;
    }
    RansState s1, s2;
    decode_initial_state(s1, s2);
    if (pos == 0) {
      dst_[pos++] = uint8_t(pop_bits(8, s1, s2));
    }
    while (pos < boundary) {
      if (stream_.error) {
        break;
      }
      const size_t model_index = pos % 4;
      const uint32_t command = pop_model(command_models_[model_index], s1, s2);
      if (command >= 256) {
        if (!decode_copy(command, s1, s2, pos, r_error)) {
          return false;
        }
      }
      else {
        if (delta_offset_ > pos) {
          r_error = "flusso BitKnit2 non valido (letterale prima dell'inizio)";
          return false;
        }
        dst_[pos] = uint8_t(command + dst_[pos - delta_offset_]);
        pos++;
      }
    }
    if (stream_.error) {
      r_error = "flusso BitKnit2 terminato in mezzo a un quanto";
      return false;
    }
    if (s1.bits != 0x10000 || s2.bits != 0x10000) {
      r_error = "flusso BitKnit2 corrotto (stato rANS finale errato)";
      return false;
    }
    return true;
  }

  bool decode_copy(uint32_t command, RansState &s1, RansState &s2, size_t &pos, std::string &r_error)
  {
    const size_t model_index = pos % 4;
    uint32_t copy_length;
    if (command < 288) {
      copy_length = command - 254;
    }
    else {
      const uint32_t copy_length_length = command - 287;
      const uint32_t copy_length_bits = pop_bits(int(copy_length_length), s1, s2);
      copy_length = (1u << copy_length_length) + copy_length_bits + 32;
    }
    uint32_t copy_offset;
    const uint32_t cache_ref = pop_model(cache_models_[model_index], s1, s2);
    if (cache_ref < 8) {
      copy_offset = offset_cache_.hit(cache_ref);
    }
    else {
      const uint32_t copy_offset_length = pop_model(offset_model_, s1, s2);
      uint32_t copy_offset_bits = pop_bits(int(copy_offset_length % 16), s1, s2);
      if (copy_offset_length >= 16) {
        copy_offset_bits = (copy_offset_bits << 16) | stream_.pop();
      }
      copy_offset = (32u << copy_offset_length) + (copy_offset_bits << 5) - 32 +
                    (cache_ref - 7);
      offset_cache_.insert(copy_offset);
    }
    if (stream_.error) {
      r_error = "flusso BitKnit2 terminato in mezzo a una copia";
      return false;
    }
    if (copy_offset == 0 || copy_offset > pos) {
      r_error = "flusso BitKnit2 non valido (offset di copia)";
      return false;
    }
    if (copy_length > dst_len_ - pos) {
      r_error = "flusso BitKnit2 non valido (lunghezza di copia)";
      return false;
    }
    delta_offset_ = copy_offset;
    for (uint32_t i = 0; i < copy_length; ++i) {
      dst_[pos] = dst_[pos - copy_offset];
      pos++;
    }
    return true;
  }

  WordStream stream_;
  uint8_t *dst_;
  size_t dst_len_;
  std::array<AdaptiveModel<1024, 300, 36, 15, 10>, 4> command_models_;
  std::array<AdaptiveModel<1024, 40, 0, 15, 10>, 4> cache_models_;
  AdaptiveModel<1024, 21, 0, 15, 10> offset_model_;
  OffsetCache offset_cache_;
  size_t delta_offset_ = 1;
};

/* ------------------------------------------------------------------------------------------ */
/* File Granny */

uint32_t rd32(const uint8_t *p)
{
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

void wr32(uint8_t *p, uint32_t v)
{
  p[0] = uint8_t(v);
  p[1] = uint8_t(v >> 8);
  p[2] = uint8_t(v >> 16);
  p[3] = uint8_t(v >> 24);
}

/** CRC32 di Granny (granny_crc.cpp: polinomio 0xEDB88320, inizio e fine con complemento). */
struct Crc32 {
  uint32_t table[256];
  uint32_t value = 0xFFFFFFFFu;
  Crc32()
  {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) {
        c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      }
      table[i] = c;
    }
  }
  void add(const uint8_t *p, size_t n)
  {
    while (n--) {
      value = table[(value ^ *p++) & 0xFF] ^ (value >> 8);
    }
  }
  uint32_t end() const
  {
    return value ^ 0xFFFFFFFFu;
  }
};

/* Layout di grn_section (11 parole a 32 bit). */
enum {
  SEC_FORMAT = 0,
  SEC_DATA_OFFSET = 1,
  SEC_DATA_SIZE = 2,
  SEC_EXPANDED_SIZE = 3,
  SEC_INTERNAL_ALIGNMENT = 4,
  SEC_FIRST16 = 5,
  SEC_FIRST8 = 6,
  SEC_FIXUP_OFFSET = 7,
  SEC_FIXUP_COUNT = 8,
  SEC_MARSHALL_OFFSET = 9,
  SEC_MARSHALL_COUNT = 10,
  SEC_WORDS = 11,
};
constexpr size_t SECTION_SIZE = SEC_WORDS * 4;
constexpr size_t POINTER_FIXUP_SIZE = 12;   /* grn_pointer_fixup */
constexpr size_t MARSHALL_FIXUP_SIZE = 16;  /* grn_mixed_marshalling_fixup */
constexpr size_t MAGIC_SIZE = 32;           /* grn_file_magic_value */

size_t align4(size_t v)
{
  return (v + 3) & ~size_t(3);
}

/** Legge una tabella di fixup: per BitKnit2 e' [dimensione compressa a 32 bit][flusso]. */
bool read_table(const uint8_t *data,
                size_t size,
                uint32_t format,
                uint32_t offset,
                uint32_t count,
                size_t entry_size,
                std::vector<uint8_t> &r_table,
                std::string &r_error)
{
  r_table.assign(size_t(count) * entry_size, 0);
  if (count == 0) {
    return true;
  }
  if (format == GRANNY_BLENDER_BITKNIT2) {
    if (size_t(offset) + 4 > size) {
      r_error = "tabella di fixup compressa fuori dal file";
      return false;
    }
    const uint32_t compressed = rd32(data + offset);
    if (size_t(offset) + 4 + compressed > size) {
      r_error = "tabella di fixup compressa fuori dal file";
      return false;
    }
    std::string e;
    if (!granny_bitknit2_decompress(
            data + offset + 4, compressed, r_table.data(), r_table.size(), e))
    {
      r_error = "tabella di fixup: " + e;
      return false;
    }
    return true;
  }
  if (size_t(offset) + r_table.size() > size) {
    r_error = "tabella di fixup fuori dal file";
    return false;
  }
  std::memcpy(r_table.data(), data + offset, r_table.size());
  return true;
}

/* I corpi delle due funzioni pubbliche stanno dentro il namespace (niente "using namespace" a
 * livello di file, che in una unity build passerebbe ai file seguenti); le funzioni globali
 * dichiarate nell'header li inoltrano, in fondo al file. */
bool decompress_impl(
    const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len, std::string &r_error)
{
  if (dst_len == 0) {
    return true;
  }
  Bitknit2Decoder decoder(dst, dst_len);
  if (!decoder.decode(src, src_len, r_error)) {
    return false;
  }
  /* Il flusso deve finire dove finiscono i dati compressi (al massimo un byte dispari o una
   * parola di riempimento). */
  if (decoder.remaining_words() > 1) {
    r_error = "flusso BitKnit2: " + std::to_string(decoder.remaining_words()) +
              " parole non usate dopo la fine dei dati";
    return false;
  }
  return true;
}

bool expand_file_impl(const uint8_t *data,
                      size_t size,
                      std::vector<uint8_t> &r_out,
                      GrannyBitknit2Expansion &r_info,
                      std::string &r_error)
{
  r_info = GrannyBitknit2Expansion();
  if (size < MAGIC_SIZE + 4 * 9) {
    r_error = "file troppo corto per un header Granny";
    return false;
  }
  const uint32_t header_size = rd32(data + 16);
  const uint32_t header_format = rd32(data + 20);
  const uint8_t *header = data + MAGIC_SIZE;
  const uint32_t version = rd32(header + 0);
  const uint32_t section_array_offset = rd32(header + 12);
  const uint32_t section_count = rd32(header + 16);
  if (version != 7 && version != 6) {
    /* Formato non riconosciuto (o big endian): lo legge Granny, che sa cosa fare. */
    return true;
  }
  if (header_format != 0 || header_size > size ||
      size_t(MAGIC_SIZE) + section_array_offset + size_t(section_count) * SECTION_SIZE >
          header_size)
  {
    /* Granny segnalera' l'errore da se'. */
    return true;
  }
  const uint8_t *sections = header + section_array_offset;
  bool any_bitknit = false;
  for (uint32_t i = 0; i < section_count; i++) {
    const uint32_t format = rd32(sections + i * SECTION_SIZE);
    r_info.original_formats.push_back(format);
    if (format == GRANNY_BLENDER_BITKNIT1) {
      r_error = "sezione " + std::to_string(i) +
                " compressa con BitKnit1 (Granny 2.10), non supportata";
      return false;
    }
    if (format == GRANNY_BLENDER_BITKNIT2) {
      any_bitknit = true;
    }
  }
  if (!any_bitknit) {
    return true;
  }

  /* Nuovo file: header (con la tabella delle sezioni) invariato salvo i campi aggiornati, poi i
   * dati delle sezioni e le tabelle di fixup, allineati a 4 byte. */
  std::vector<uint8_t> out(data, data + header_size);
  std::vector<std::vector<uint8_t>> section_data(section_count);
  std::vector<std::vector<uint8_t>> fixups(section_count), marshalls(section_count);
  for (uint32_t i = 0; i < section_count; i++) {
    const uint8_t *s = sections + i * SECTION_SIZE;
    uint32_t w[SEC_WORDS];
    for (int k = 0; k < SEC_WORDS; k++) {
      w[k] = rd32(s + k * 4);
    }
    const std::string where = "sezione " + std::to_string(i) + ": ";
    if (size_t(w[SEC_DATA_OFFSET]) + w[SEC_DATA_SIZE] > size) {
      r_error = where + "dati fuori dal file";
      return false;
    }
    if (w[SEC_FORMAT] == GRANNY_BLENDER_BITKNIT2) {
      section_data[i].assign(w[SEC_EXPANDED_SIZE], 0);
      std::string e;
      if (!granny_bitknit2_decompress(data + w[SEC_DATA_OFFSET],
                                      w[SEC_DATA_SIZE],
                                      section_data[i].data(),
                                      section_data[i].size(),
                                      e))
      {
        r_error = where + e;
        return false;
      }
    }
    else {
      section_data[i].assign(data + w[SEC_DATA_OFFSET],
                             data + w[SEC_DATA_OFFSET] + w[SEC_DATA_SIZE]);
    }
    if (!read_table(data,
                    size,
                    w[SEC_FORMAT],
                    w[SEC_FIXUP_OFFSET],
                    w[SEC_FIXUP_COUNT],
                    POINTER_FIXUP_SIZE,
                    fixups[i],
                    r_error) ||
        !read_table(data,
                    size,
                    w[SEC_FORMAT],
                    w[SEC_MARSHALL_OFFSET],
                    w[SEC_MARSHALL_COUNT],
                    MARSHALL_FIXUP_SIZE,
                    marshalls[i],
                    r_error))
    {
      r_error = where + r_error;
      return false;
    }
  }

  /* Controlli di coerenza delle tabelle decompresse. */
  auto expanded_size = [&](uint32_t section) -> uint32_t {
    return rd32(sections + section * SECTION_SIZE + SEC_EXPANDED_SIZE * 4);
  };
  for (uint32_t i = 0; i < section_count; i++) {
    const std::string where = "sezione " + std::to_string(i) + ": ";
    const uint32_t own = expanded_size(i);
    for (size_t f = 0; f < fixups[i].size(); f += POINTER_FIXUP_SIZE) {
      const uint32_t from = rd32(&fixups[i][f]);
      const uint32_t to_section = rd32(&fixups[i][f + 4]);
      const uint32_t to_offset = rd32(&fixups[i][f + 8]);
      if (size_t(from) + 4 > own || to_section >= section_count ||
          to_offset > expanded_size(to_section))
      {
        r_error = where + "fixup dei puntatori incoerente dopo la decompressione";
        return false;
      }
    }
    for (size_t f = 0; f < marshalls[i].size(); f += MARSHALL_FIXUP_SIZE) {
      const uint32_t offset = rd32(&marshalls[i][f + 4]);
      const uint32_t type_section = rd32(&marshalls[i][f + 8]);
      const uint32_t type_offset = rd32(&marshalls[i][f + 12]);
      if (offset > own || type_section >= section_count ||
          type_offset > expanded_size(type_section))
      {
        r_error = where + "fixup di marshalling incoerente dopo la decompressione";
        return false;
      }
    }
  }

  uint8_t *out_sections = out.data() + MAGIC_SIZE + section_array_offset;
  for (uint32_t i = 0; i < section_count; i++) {
    out.resize(align4(out.size()), 0);
    uint8_t *s = out.data() + MAGIC_SIZE + section_array_offset + i * SECTION_SIZE;
    const size_t offset = out.size();
    out.insert(out.end(), section_data[i].begin(), section_data[i].end());
    out_sections = out.data() + MAGIC_SIZE + section_array_offset;
    s = out_sections + i * SECTION_SIZE;
    if (rd32(s + SEC_FORMAT * 4) == GRANNY_BLENDER_BITKNIT2) {
      wr32(s + SEC_FORMAT * 4, GRANNY_BLENDER_NO_COMPRESSION);
    }
    wr32(s + SEC_DATA_OFFSET * 4, uint32_t(offset));
    wr32(s + SEC_DATA_SIZE * 4, uint32_t(section_data[i].size()));
  }
  for (uint32_t i = 0; i < section_count; i++) {
    out.resize(align4(out.size()), 0);
    uint8_t *s = out.data() + MAGIC_SIZE + section_array_offset + i * SECTION_SIZE;
    wr32(s + SEC_FIXUP_OFFSET * 4, uint32_t(out.size()));
    out.insert(out.end(), fixups[i].begin(), fixups[i].end());
    out.resize(align4(out.size()), 0);
    s = out.data() + MAGIC_SIZE + section_array_offset + i * SECTION_SIZE;
    wr32(s + SEC_MARSHALL_OFFSET * 4, uint32_t(out.size()));
    out.insert(out.end(), marshalls[i].begin(), marshalls[i].end());
  }
  /* TotalSize e CRC (come FileCRCIsValid: tabella delle sezioni, poi tutto dopo l'header). */
  wr32(out.data() + MAGIC_SIZE + 4, uint32_t(out.size()));
  Crc32 crc;
  crc.add(out.data() + MAGIC_SIZE + section_array_offset, size_t(section_count) * SECTION_SIZE);
  crc.add(out.data() + header_size, out.size() - header_size);
  wr32(out.data() + MAGIC_SIZE + 8, crc.end());

  r_out.swap(out);
  r_info.expanded = true;
  return true;
}

}  // namespace granny_bitknit2_detail

bool granny_bitknit2_decompress(
    const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len, std::string &r_error)
{
  return granny_bitknit2_detail::decompress_impl(src, src_len, dst, dst_len, r_error);
}

bool granny_bitknit2_expand_file(const uint8_t *data,
                                 size_t size,
                                 std::vector<uint8_t> &r_out,
                                 GrannyBitknit2Expansion &r_info,
                                 std::string &r_error)
{
  return granny_bitknit2_detail::expand_file_impl(data, size, r_out, r_info, r_error);
}
