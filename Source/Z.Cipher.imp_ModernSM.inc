{
 * ============================================================================
 * Z.Cipher.imp_ModernSM.inc
 *
 * Chinese national block cipher SM4 (GB/T 32907-2016) and SM4-GCM
 * (GB/T 32907 block cipher in NIST SP 800-38D GCM mode, 128-bit block).
 * SM2 elliptic curve operations live in Z.Cipher.imp_ModernSM2.inc.
 * ============================================================================
 *}

type
  TZModSm4Ctx = record
    rk: array [0 .. 31] of DWORD;
  end;

const
  { SM4 fixed S-box (GB/T 32907-2016, Table 1) }
  ZModSm4SBox: array [0 .. 255] of Byte = (
    $D6, $90, $E9, $FE, $CC, $E1, $3D, $B7, $16, $B6, $14, $C2, $28, $FB, $2C, $05,
    $2B, $67, $9A, $76, $2A, $BE, $04, $C3, $AA, $44, $13, $26, $49, $86, $06, $99,
    $9C, $42, $50, $F4, $91, $EF, $98, $7A, $33, $54, $0B, $43, $ED, $CF, $AC, $62,
    $E4, $B3, $1C, $A9, $C9, $08, $E8, $95, $80, $DF, $94, $FA, $75, $8F, $3F, $A6,
    $47, $07, $A7, $FC, $F3, $73, $17, $BA, $83, $59, $3C, $19, $E6, $85, $4F, $A8,
    $68, $6B, $81, $B2, $71, $64, $DA, $8B, $F8, $EB, $0F, $4B, $70, $56, $9D, $35,
    $1E, $24, $0E, $5E, $63, $58, $D1, $A2, $25, $22, $7C, $3B, $01, $21, $78, $87,
    $D4, $00, $46, $57, $9F, $D3, $27, $52, $4C, $36, $02, $E7, $A0, $C4, $C8, $9E,
    $EA, $BF, $8A, $D2, $40, $C7, $38, $B5, $A3, $F7, $F2, $CE, $F9, $61, $15, $A1,
    $E0, $AE, $5D, $A4, $9B, $34, $1A, $55, $AD, $93, $32, $30, $F5, $8C, $B1, $E3,
    $1D, $F6, $E2, $2E, $82, $66, $CA, $60, $C0, $29, $23, $AB, $0D, $53, $4E, $6F,
    $D5, $DB, $37, $45, $DE, $FD, $8E, $2F, $03, $FF, $6A, $72, $6D, $6C, $5B, $51,
    $8D, $1B, $AF, $92, $BB, $DD, $BC, $7F, $11, $D9, $5C, $41, $1F, $10, $5A, $D8,
    $0A, $C1, $31, $88, $A5, $CD, $7B, $BD, $2D, $74, $D0, $12, $B8, $E5, $B4, $B0,
    $89, $69, $97, $4A, $0C, $96, $77, $7E, $65, $B9, $F1, $09, $C5, $6E, $C6, $84,
    $18, $F0, $7D, $EC, $3A, $DC, $4D, $20, $79, $EE, $5F, $3E, $D7, $CB, $39, $48);

{
 * Round-key expansion (GB/T 32907-2016, section 6.3).
 * MK is loaded as four big-endian 32-bit words; the system parameter
 * FK and the fixed constants CK[i] are XORed into the key schedule.
 *}
procedure ZModSm4Setup(var Ctx: TZModSm4Ctx; Key: PByte);
const
  FK0 = DWORD($A3B1BAC6);
  FK1 = DWORD($56AA3350);
  FK2 = DWORD($677D9197);
  FK3 = DWORD($B27022DC);
var
  k: array [0 .. 3] of DWORD;
  i: Integer;
  tmp, ck: DWORD;
  b0, b1, b2, b3: Byte;
begin
  k[0] := ZModLoadBE32(Key) xor FK0;
  k[1] := ZModLoadBE32(Key + 4) xor FK1;
  k[2] := ZModLoadBE32(Key + 8) xor FK2;
  k[3] := ZModLoadBE32(Key + 12) xor FK3;
  for i := 0 to 31 do
  begin
    tmp := k[(i + 1) mod 4] xor k[(i + 2) mod 4] xor k[(i + 3) mod 4];
    { CK[i]: byte j is ((4*i + j) * 7) mod 256 }
    b0 := Byte(((4 * i) * 7) and $FF);
    b1 := Byte(((4 * i + 1) * 7) and $FF);
    b2 := Byte(((4 * i + 2) * 7) and $FF);
    b3 := Byte(((4 * i + 3) * 7) and $FF);
    ck := (DWORD(b0) shl 24) or (DWORD(b1) shl 16) or (DWORD(b2) shl 8) or DWORD(b3);
    tmp := tmp xor ck;
    tmp := DWORD(ZModSm4SBox[(tmp shr 24) and $FF]) shl 24 or
      DWORD(ZModSm4SBox[(tmp shr 16) and $FF]) shl 16 or
      DWORD(ZModSm4SBox[(tmp shr 8) and $FF]) shl 8 or
      DWORD(ZModSm4SBox[tmp and $FF]);
    tmp := tmp xor ZModRol32(tmp, 13) xor ZModRol32(tmp, 23);
    k[i mod 4] := k[i mod 4] xor tmp;
    Ctx.rk[i] := k[i mod 4];
  end;
end;

{
 * SM4 nonlinear transform T: S-box substitution followed by the linear
 * diffusion L(B) = B ^ rol(B,2) ^ rol(B,10) ^ rol(B,18) ^ rol(B,24).
 *}
function ZModSm4T(x: DWORD): DWORD; {$IFDEF INLINE_ASM} inline; {$ENDIF INLINE_ASM}
var
  b: DWORD;
begin
  b := DWORD(ZModSm4SBox[(x shr 24) and $FF]) shl 24 or
    DWORD(ZModSm4SBox[(x shr 16) and $FF]) shl 16 or
    DWORD(ZModSm4SBox[(x shr 8) and $FF]) shl 8 or
    DWORD(ZModSm4SBox[x and $FF]);
  Result := b xor ZModRol32(b, 2) xor ZModRol32(b, 10) xor ZModRol32(b, 18) xor ZModRol32(b, 24);
end;

{
 * Encrypt or decrypt one 128-bit block.  Decrypt reuses the encryption
 * round function with the round keys consumed in reverse order.
 *}
procedure ZModSm4Block(const Ctx: TZModSm4Ctx; InBlock, OutBlock: PByte; Decrypt: Boolean);
var
  x0, x1, x2, x3, t, nx: DWORD;
  i, ri: Integer;
begin
  x0 := ZModLoadBE32(InBlock);
  x1 := ZModLoadBE32(InBlock + 4);
  x2 := ZModLoadBE32(InBlock + 8);
  x3 := ZModLoadBE32(InBlock + 12);
  for i := 0 to 31 do
  begin
    if Decrypt then
      ri := 31 - i
    else
      ri := i;
    t := x1 xor x2 xor x3 xor Ctx.rk[ri];
    nx := x0 xor ZModSm4T(t);
    x0 := x1;
    x1 := x2;
    x2 := x3;
    x3 := nx;
  end;
  { Reverse order on output: X35, X34, X33, X32 }
  ZModStoreBE32(OutBlock, x3);
  ZModStoreBE32(OutBlock + 4, x2);
  ZModStoreBE32(OutBlock + 8, x1);
  ZModStoreBE32(OutBlock + 12, x0);
end;

class function TModernCrypto.SM4_ECB_Encrypt(const Key, Block: TBytes): TBytes;
var
  ctx: TZModSm4Ctx;
  outBlk: array [0 .. 15] of Byte;
  i: Integer;
begin
  Result := nil;
  if (Length(Key) <> 16) or (Length(Block) <> 16) then
    Exit;
  ZModSm4Setup(ctx, @Key[0]);
  ZModSm4Block(ctx, @Block[0], @outBlk[0], False);
  SetLength(Result, 16);
  CopyPtr(@outBlk[0], @Result[0], 16);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

class function TModernCrypto.SM4_ECB_Decrypt(const Key, Block: TBytes): TBytes;
var
  ctx: TZModSm4Ctx;
  outBlk: array [0 .. 15] of Byte;
begin
  Result := nil;
  if (Length(Key) <> 16) or (Length(Block) <> 16) then
    Exit;
  ZModSm4Setup(ctx, @Key[0]);
  ZModSm4Block(ctx, @Block[0], @outBlk[0], True);
  SetLength(Result, 16);
  CopyPtr(@outBlk[0], @Result[0], 16);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

{
 * SM4-GCM GCTR: counter-mode encryption with SM4 and a 32-bit
 * big-endian counter increment, identical framing to AES-GCM.
 *}
procedure ZModSm4GcmGctr(const Ctx: TZModSm4Ctx; J0: PByte; InData: PByte; Len: NativeInt; OutData: PByte);
var
  ctr, ks: array [0 .. 15] of Byte;
  pos, take, i: Integer;
begin
  CopyPtr(J0, @ctr[0], 16);
  pos := 0;
  while pos < Len do
  begin
    ZModInc32BE(ctr);
    ZModSm4Block(Ctx, @ctr[0], @ks[0], False);
    take := Len - pos;
    if take > 16 then
      take := 16;
    for i := 0 to take - 1 do
      OutData[pos + i] := InData[pos + i] xor ks[i];
    Inc(pos, take);
  end;
  ZModSecureZero(@ks[0], SizeOf(ks));
  ZModSecureZero(@ctr[0], SizeOf(ctr));
end;

{
 * Compute the full 16-byte GCM tag over AAD and ciphertext using SM4.
 *}
procedure ZModSm4GcmComputeTag(const Ctx: TZModSm4Ctx; const HBlock: array of Byte; J0: PByte;
  AAD: PByte; AADLen: NativeInt; Cipher: PByte; CipherLen: NativeInt; TagFull: PByte);
var
  g: TZModGHashCtx;
  lenBlock, s, t: array [0 .. 15] of Byte;
  j: Integer;
begin
  ZModGHashInit(g, HBlock, False);
  ZModGHashUpdateBytes(g, AAD, AADLen);
  ZModGHashUpdateBytes(g, Cipher, CipherLen);
  ZModStoreBE64(@lenBlock[0], UInt64(AADLen) * 8);
  ZModStoreBE64(@lenBlock[8], UInt64(CipherLen) * 8);
  ZModGHashUpdateBlock(g, @lenBlock[0]);
  ZModGHashResult(g, @s[0]);
  ZModSm4Block(Ctx, J0, @t[0], False);
  for j := 0 to 15 do
    TagFull[j] := s[j] xor t[j];
  ZModSecureZero(@t[0], SizeOf(t));
  ZModSecureZero(@s[0], SizeOf(s));
end;

class function TModernCrypto.SM4_GCM_Seal(const Key, Nonce, AAD, Plain: TBytes; TagLen: Integer; out Tag: TBytes): TBytes;
var
  ctx: TZModSm4Ctx;
  zero, hblock, j0, tagFull: array [0 .. 15] of Byte;
  aadP, plainP: PByte;
begin
  Result := nil;
  Tag := nil;
  if (TagLen < 12) or (TagLen > 16) then
    Exit;
  if Length(Key) <> 16 then
    Exit;
  if Length(Nonce) = 0 then
    Exit;
  ZModSm4Setup(ctx, @Key[0]);
  FillPtr(@zero[0], 16, 0);
  ZModSm4Block(ctx, @zero[0], @hblock[0], False);
  ZModGcmComputeJ0(hblock, @Nonce[0], Length(Nonce), @j0[0]);
  SetLength(Result, Length(Plain));
  aadP := ZModTBytesToPtr(AAD);
  plainP := ZModTBytesToPtr(Plain);
  if Length(Plain) > 0 then
    ZModSm4GcmGctr(ctx, @j0[0], plainP, Length(Plain), @Result[0]);
  ZModSm4GcmComputeTag(ctx, hblock, @j0[0], aadP, Length(AAD),
    ZModTBytesToPtr(Result), Length(Result), @tagFull[0]);
  SetLength(Tag, TagLen);
  CopyPtr(@tagFull[0], @Tag[0], TagLen);
  ZModSecureZero(@ctx, SizeOf(ctx));
  ZModSecureZero(@tagFull[0], SizeOf(tagFull));
  ZModSecureZero(@hblock[0], SizeOf(hblock));
end;

class function TModernCrypto.SM4_GCM_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
var
  ctx: TZModSm4Ctx;
  zero, hblock, j0, tagFull: array [0 .. 15] of Byte;
  aadP, cipherP: PByte;
begin
  Result := False;
  Plain := nil;
  if (Length(Tag) < 12) or (Length(Tag) > 16) then
    Exit;
  if Length(Key) <> 16 then
    Exit;
  if Length(Nonce) = 0 then
    Exit;
  ZModSm4Setup(ctx, @Key[0]);
  FillPtr(@zero[0], 16, 0);
  ZModSm4Block(ctx, @zero[0], @hblock[0], False);
  ZModGcmComputeJ0(hblock, @Nonce[0], Length(Nonce), @j0[0]);
  aadP := ZModTBytesToPtr(AAD);
  cipherP := ZModTBytesToPtr(Cipher);
  ZModSm4GcmComputeTag(ctx, hblock, @j0[0], aadP, Length(AAD), cipherP, Length(Cipher), @tagFull[0]);
  if not ZModConstTimeEq(@tagFull[0], @Tag[0], Length(Tag)) then
  begin
    ZModSecureZero(@ctx, SizeOf(ctx));
    Exit;
  end;
  SetLength(Plain, Length(Cipher));
  if Length(Cipher) > 0 then
    ZModSm4GcmGctr(ctx, @j0[0], cipherP, Length(Cipher), @Plain[0]);
  ZModSecureZero(@ctx, SizeOf(ctx));
  ZModSecureZero(@tagFull[0], SizeOf(tagFull));
  ZModSecureZero(@hblock[0], SizeOf(hblock));
  Result := True;
end;