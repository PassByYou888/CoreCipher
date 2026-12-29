{
 * ============================================================================
 * Z.Cipher.imp_ModernAscon.inc
 *
 * Ascon (NIST SP 800-232, August 2025 final standard):
 *   - Ascon-AEAD128  : 128-bit key, 128-bit nonce, 128-bit tag, rate 128 bits
 *   - Ascon-Hash256  : 256-bit digest, rate 64 bits, 12-round permutation
 *
 * All state words are 64-bit and bytes are mapped little-endian, matching the
 * NIST byte-oriented reference definition ("xor byte i" touches bits
 * 8*(i mod 8) of word i div 8).
 * ============================================================================
 *}

type
  TZModAsconState = array [0 .. 4] of UInt64;

{
 * Return byte i of the 320-bit Ascon state in little-endian byte order.
 *}
function ZModAsconGetByte(const S: TZModAsconState; i: Integer): Byte; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  Result := Byte((S[i div 8] shr (8 * (i mod 8))) and $FF);
end;

{
 * XOR byte i of the 320-bit Ascon state with Value.
 *}
procedure ZModAsconXorByte(var S: TZModAsconState; i: Integer; Value: Byte); {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
begin
  S[i div 8] := S[i div 8] xor (UInt64(Value) shl (8 * (i mod 8)));
end;

{
 * Ascon permutation p^Rounds.  Rounds must be 8 or 12; the round constants
 * used are the last Rounds entries of the 12-entry table (0xf0 .. 0x4b).
 * The substitution layer uses the reference chi mapping with sequential
 * updates, which is bit-exact with the NIST Figure 3 bitsliced circuit.
 *}
procedure ZModAsconPermute(var S: TZModAsconState; Rounds: Integer);
const
  RC: array [0 .. 11] of Byte = (
    $F0, $E1, $D2, $C3, $B4, $A5, $96, $87, $78, $69, $5A, $4B);
var
  r: Integer;
  x0, x1, x2, x3, x4: UInt64;
  t0, t1, t2, t3, t4: UInt64;
begin
  x0 := S[0];
  x1 := S[1];
  x2 := S[2];
  x3 := S[3];
  x4 := S[4];
  if Rounds = 12 then
    r := 0
  else
    r := 12 - Rounds;
  while r < 12 do
  begin
    { p_C: add the round constant to lane 2 }
    x2 := x2 xor UInt64(RC[r]);
    { p_S: substitution layer (SP 800-232 Figure 3 bitsliced circuit) }
    x0 := x0 xor x4;
    x4 := x4 xor x3;
    x2 := x2 xor x1;
    t0 := x0 xor ((not x1) and x2);
    t1 := x1 xor ((not x2) and x3);
    t2 := x2 xor ((not x3) and x4);
    t3 := x3 xor ((not x4) and x0);
    t4 := x4 xor ((not x0) and x1);
    t1 := t1 xor t0;
    t0 := t0 xor t4;
    t3 := t3 xor t2;
    t2 := not t2;
    { p_L: linear diffusion layer }
    S[0] := t0 xor ZModRor64(t0, 19) xor ZModRor64(t0, 28);
    S[1] := t1 xor ZModRor64(t1, 61) xor ZModRor64(t1, 39);
    S[2] := t2 xor ZModRor64(t2, 1) xor ZModRor64(t2, 6);
    S[3] := t3 xor ZModRor64(t3, 10) xor ZModRor64(t3, 17);
    S[4] := t4 xor ZModRor64(t4, 7) xor ZModRor64(t4, 41);
    x0 := S[0];
    x1 := S[1];
    x2 := S[2];
    x3 := S[3];
    x4 := S[4];
    Inc(r);
  end;
  S[0] := x0;
  S[1] := x1;
  S[2] := x2;
  S[3] := x3;
  S[4] := x4;
end;

{
 * Initialize the Ascon-AEAD128 state and absorb the associated data.
 * The IV 0x00001000808c0001 encodes version, algorithm and parameters of
 * the final SP 800-232 Ascon-AEAD128 instance.
 *}
function ZModAsconInit(const Key, Nonce, AAD: TBytes; out S: TZModAsconState): Boolean;
var
  k0, k1: UInt64;
  aadLen, pos, rem, i: Integer;
begin
  Result := False;
  if (Length(Key) <> 16) or (Length(Nonce) <> 16) then
    Exit;
  k0 := ZModLoadLE64(@Key[0]);
  k1 := ZModLoadLE64(@Key[8]);
  S[0] := UInt64($00001000808C0001);
  S[1] := k0;
  S[2] := k1;
  S[3] := ZModLoadLE64(@Nonce[0]);
  S[4] := ZModLoadLE64(@Nonce[8]);
  ZModAsconPermute(S, 12);
  S[3] := S[3] xor k0;
  S[4] := S[4] xor k1;
  aadLen := Length(AAD);
  if aadLen > 0 then
  begin
    pos := 0;
    while aadLen - pos >= 16 do
    begin
      S[0] := S[0] xor ZModLoadLE64(@AAD[pos]);
      S[1] := S[1] xor ZModLoadLE64(@AAD[pos + 8]);
      ZModAsconPermute(S, 8);
      Inc(pos, 16);
    end;
    rem := aadLen - pos;
    for i := 0 to rem - 1 do
      ZModAsconXorByte(S, i, AAD[pos + i]);
    ZModAsconXorByte(S, rem, 1);
    ZModAsconPermute(S, 8);
  end;
  { Domain separation between associated data and message phases }
  S[4] := S[4] xor UInt64($8000000000000000);
  Result := True;
end;

{
 * Finish the Ascon-AEAD128 state and derive the 128-bit tag.
 *}
procedure ZModAsconFinalize(var S: TZModAsconState; const Key: TBytes; out Tag: TBytes);
var
  k0, k1: UInt64;
begin
  k0 := ZModLoadLE64(@Key[0]);
  k1 := ZModLoadLE64(@Key[8]);
  S[2] := S[2] xor k0;
  S[3] := S[3] xor k1;
  ZModAsconPermute(S, 12);
  S[3] := S[3] xor k0;
  S[4] := S[4] xor k1;
  SetLength(Tag, 16);
  ZModStoreLE64(@Tag[0], S[3]);
  ZModStoreLE64(@Tag[8], S[4]);
end;

{
 * Absorb ciphertext into the state (used for tag verification before any
 * plaintext is released).  Mirrors the encryption phase byte for byte.
 *}
procedure ZModAsconAbsorbCipher(var S: TZModAsconState; const Cipher: TBytes);
var
  cLen, pos, rem, i: Integer;
begin
  cLen := Length(Cipher);
  pos := 0;
  while cLen - pos >= 16 do
  begin
    S[0] := ZModLoadLE64(@Cipher[pos]);
    S[1] := ZModLoadLE64(@Cipher[pos + 8]);
    ZModAsconPermute(S, 8);
    Inc(pos, 16);
  end;
  rem := cLen - pos;
  for i := 0 to rem - 1 do
  begin
    { Replace the keystream byte in the state by the ciphertext byte }
    ZModAsconXorByte(S, i, ZModAsconGetByte(S, i) xor Cipher[pos + i]);
  end;
  ZModAsconXorByte(S, rem, 1);
end;

{
 * Encrypt and authenticate with Ascon-AEAD128.
 *}
function ZModAsconAeadSeal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes;
var
  S: TZModAsconState;
  pLen, pos, rem, i: Integer;
  c: Byte;
begin
  Result := nil;
  Tag := nil;
  if not ZModAsconInit(Key, Nonce, AAD, S) then
    Exit;
  pLen := Length(Plain);
  SetLength(Result, pLen);
  pos := 0;
  while pLen - pos >= 16 do
  begin
    S[0] := S[0] xor ZModLoadLE64(@Plain[pos]);
    S[1] := S[1] xor ZModLoadLE64(@Plain[pos + 8]);
    ZModStoreLE64(@Result[pos], S[0]);
    ZModStoreLE64(@Result[pos + 8], S[1]);
    ZModAsconPermute(S, 8);
    Inc(pos, 16);
  end;
  rem := pLen - pos;
  for i := 0 to rem - 1 do
  begin
    ZModAsconXorByte(S, i, Plain[pos + i]);
    c := ZModAsconGetByte(S, i);
    Result[pos + i] := c;
  end;
  ZModAsconXorByte(S, rem, 1);
  ZModAsconFinalize(S, Key, Tag);
end;

{
 * Verify and decrypt with Ascon-AEAD128.  Plain is produced only after the
 * tag comparison succeeds; comparison runs in constant time.
 *}
function ZModAsconAeadOpen(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
var
  S, V: TZModAsconState;
  expectedTag: TBytes;
  cLen, pos, rem, i: Integer;
  ks, c: Byte;
begin
  Result := False;
  Plain := nil;
  if Length(Tag) <> 16 then
    Exit;
  if not ZModAsconInit(Key, Nonce, AAD, S) then
    Exit;
  V := S;
  ZModAsconAbsorbCipher(V, Cipher);
  ZModAsconFinalize(V, Key, expectedTag);
  if not ZModConstTimeEq(@expectedTag[0], @Tag[0], 16) then
    Exit;
  { Tag verified: decrypt from the saved pre-message state }
  cLen := Length(Cipher);
  SetLength(Plain, cLen);
  pos := 0;
  while cLen - pos >= 16 do
  begin
    S[0] := S[0] xor ZModLoadLE64(@Cipher[pos]);
    S[1] := S[1] xor ZModLoadLE64(@Cipher[pos + 8]);
    ZModStoreLE64(@Plain[pos], S[0]);
    ZModStoreLE64(@Plain[pos + 8], S[1]);
    S[0] := ZModLoadLE64(@Cipher[pos]);
    S[1] := ZModLoadLE64(@Cipher[pos + 8]);
    ZModAsconPermute(S, 8);
    Inc(pos, 16);
  end;
  rem := cLen - pos;
  for i := 0 to rem - 1 do
  begin
    ks := ZModAsconGetByte(S, i);
    c := Cipher[pos + i];
    Plain[pos + i] := ks xor c;
    { Replace the keystream byte in the state by the ciphertext byte }
    ZModAsconXorByte(S, i, ks xor c);
  end;
  ZModAsconXorByte(S, rem, 1);
  Result := True;
end;

{
 * Ascon-Hash256 per NIST SP 800-232: 12-round permutation, 8-byte rate,
 * initial state IV = 0x0000080100cc0002, 32-byte digest.
 *}
function ZModAsconHash(const Data: TBytes): TBytes;
var
  S: TZModAsconState;
  pos, len, i: Integer;
  b: Byte;
begin
  S[0] := UInt64($0000080100CC0002);
  S[1] := 0;
  S[2] := 0;
  S[3] := 0;
  S[4] := 0;
  ZModAsconPermute(S, 12);
  pos := 0;
  len := Length(Data);
  for i := 0 to len - 1 do
  begin
    ZModAsconXorByte(S, pos, Data[i]);
    Inc(pos);
    if pos = 8 then
    begin
      ZModAsconPermute(S, 12);
      pos := 0;
    end;
  end;
  ZModAsconXorByte(S, pos, 1);
  ZModAsconPermute(S, 12);
  SetLength(Result, 32);
  pos := 0;
  for i := 0 to 31 do
  begin
    if pos = 8 then
    begin
      ZModAsconPermute(S, 12);
      pos := 0;
    end;
    b := ZModAsconGetByte(S, pos);
    Result[i] := b;
    Inc(pos);
  end;
end;

class function TModernCrypto.Ascon_AEAD128_Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes;
begin
  Result := ZModAsconAeadSeal(Key, Nonce, AAD, Plain, Tag);
end;

class function TModernCrypto.Ascon_AEAD128_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
begin
  Result := ZModAsconAeadOpen(Key, Nonce, AAD, Tag, Cipher, Plain);
end;

class function TModernCrypto.Ascon_Hash(const Data: TBytes): TBytes;
begin
  Result := ZModAsconHash(Data);
end;
