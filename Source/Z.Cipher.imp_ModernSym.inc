{
 * ============================================================================
 * Z.Cipher.imp_ModernSym.inc
 *
 * Symmetric primitives of the modern suite:
 *   - AES-128/192/256 single block (delegating to the Z.AES core) and CTR
 *   - AES-GCM (NIST SP 800-38D)
 *   - AES-GCM-SIV (RFC 8452, POLYVAL built on the GHASH field arithmetic)
 *   - ChaCha20, Poly1305 and ChaCha20-Poly1305 AEAD (RFC 8439)
 *
 * The AES block cipher itself is the verified Z.AES implementation; this
 * file only adds the modern modes of operation around it.
 *
 * All counter arithmetic, padding and length encoding follow the RFCs byte
 * for byte, independent of host endianness or alignment.
 * ============================================================================
 * }

{$IFDEF RangeCheck}{$R-}{$ENDIF}
{$IFDEF OverflowCheck}{$Q-}{$ENDIF}

{ ============================================================================ }
{ Section 1: AES block helper around Z.AES                                       }
{ ============================================================================ }

type
  TZModAesCtx = record
    KeyBits: Integer;
    EK128: TAESExpandedKey128;
    EK192: TAESExpandedKey192;
    EK256: TAESExpandedKey256;
  end;

function ZModAesInit(var Ctx: TZModAesCtx; Key: PByte; KeyLen: Integer): Boolean;
var
  k128: TAESKey128;
  k192: TAESKey192;
  k256: TAESKey256;
begin
  Result := False;
  Ctx.KeyBits := KeyLen * 8;
  case KeyLen of
    16:
      begin
        CopyPtr(Key, @k128[0], 16);
        ExpandAESKeyForEncryption(k128, Ctx.EK128);
        Result := True;
      end;
    24:
      begin
        CopyPtr(Key, @k192[0], 24);
        ExpandAESKeyForEncryption(k192, Ctx.EK192);
        Result := True;
      end;
    32:
      begin
        CopyPtr(Key, @k256[0], 32);
        ExpandAESKeyForEncryption(k256, Ctx.EK256);
        Result := True;
      end;
  end;
  ZModSecureZero(@k128[0], SizeOf(k128));
  ZModSecureZero(@k192[0], SizeOf(k192));
  ZModSecureZero(@k256[0], SizeOf(k256));
end;

procedure ZModAesEncBlock(const Ctx: TZModAesCtx; InBlock, OutBlock: PByte);
var
  ib, ob: TAESBuffer;
begin
  CopyPtr(InBlock, @ib[0], 16);
  case Ctx.KeyBits of
    128: EncryptAES(ib, Ctx.EK128, ob);
    192: EncryptAES(ib, Ctx.EK192, ob);
    256: EncryptAES(ib, Ctx.EK256, ob);
  else
    FillPtr(@ob[0], 16, 0);
  end;
  CopyPtr(@ob[0], OutBlock, 16);
end;

function ZModAesInitDec(var Ctx: TZModAesCtx; Key: PByte; KeyLen: Integer): Boolean;
var
  k128: TAESKey128;
  k192: TAESKey192;
  k256: TAESKey256;
begin
  Result := False;
  Ctx.KeyBits := KeyLen * 8;
  case KeyLen of
    16:
      begin
        CopyPtr(Key, @k128[0], 16);
        ExpandAESKeyForDecryption(k128, Ctx.EK128);
        Result := True;
      end;
    24:
      begin
        CopyPtr(Key, @k192[0], 24);
        ExpandAESKeyForDecryption(k192, Ctx.EK192);
        Result := True;
      end;
    32:
      begin
        CopyPtr(Key, @k256[0], 32);
        ExpandAESKeyForDecryption(k256, Ctx.EK256);
        Result := True;
      end;
  end;
  ZModSecureZero(@k128[0], SizeOf(k128));
  ZModSecureZero(@k192[0], SizeOf(k192));
  ZModSecureZero(@k256[0], SizeOf(k256));
end;

procedure ZModAesDecBlock(const Ctx: TZModAesCtx; InBlock, OutBlock: PByte);
var
  ib, ob: TAESBuffer;
begin
  CopyPtr(InBlock, @ib[0], 16);
  case Ctx.KeyBits of
    128: DecryptAES(ib, Ctx.EK128, ob);
    192: DecryptAES(ib, Ctx.EK192, ob);
    256: DecryptAES(ib, Ctx.EK256, ob);
  else
    FillPtr(@ob[0], 16, 0);
  end;
  CopyPtr(@ob[0], OutBlock, 16);
end;

class function TModernCrypto.AES_ECB_Encrypt(const Key, Block: TBytes): TBytes;
var
  ctx: TZModAesCtx;
begin
  Result := nil;
  if (Length(Block) <> 16) then
      Exit;
  if not ZModAesInit(ctx, ZModTBytesToPtr(Key), Length(Key)) then
      Exit;
  SetLength(Result, 16);
  ZModAesEncBlock(ctx, @Block[0], @Result[0]);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

class function TModernCrypto.AES_ECB_Decrypt(const Key, Block: TBytes): TBytes;
var
  ctx: TZModAesCtx;
begin
  Result := nil;
  if (Length(Block) <> 16) then
      Exit;
  if not ZModAesInitDec(ctx, ZModTBytesToPtr(Key), Length(Key)) then
      Exit;
  SetLength(Result, 16);
  ZModAesDecBlock(ctx, @Block[0], @Result[0]);
  ZModSecureZero(@ctx, SizeOf(ctx));
end;

// Increment a 128-bit big-endian counter block (SP 800-38A convention).
procedure ZModIncBE128(var C: array of Byte);
var
  i: Integer;
begin
  for i := 15 downto 0 do
    begin
      inc(C[i]);
      if C[i] <> 0 then
          Exit;
    end;
end;

// Increment the low 32 bits as big-endian (GCM convention, wraps mod 2^32).
procedure ZModInc32BE(var C: array of Byte);
var
  v: DWORD;
begin
  v := (DWORD(C[12]) shl 24) or (DWORD(C[13]) shl 16) or (DWORD(C[14]) shl 8) or DWORD(C[15]);
  inc(v);
  C[12] := Byte(v shr 24);
  C[13] := Byte(v shr 16);
  C[14] := Byte(v shr 8);
  C[15] := Byte(v);
end;

// Increment the low 32 bits as little-endian (AES-GCM-SIV convention).
procedure ZModInc32LE(var C: array of Byte);
var
  v: DWORD;
begin
  v := DWORD(C[0]) or (DWORD(C[1]) shl 8) or (DWORD(C[2]) shl 16) or (DWORD(C[3]) shl 24);
  inc(v);
  C[0] := Byte(v);
  C[1] := Byte(v shr 8);
  C[2] := Byte(v shr 16);
  C[3] := Byte(v shr 24);
end;

class function TModernCrypto.AES_CTR(const Key, CounterBlock, Data: TBytes): TBytes;
var
  ctx: TZModAesCtx;
  ctr: array [0 .. 15] of Byte;
  ks, blk: array [0 .. 15] of Byte;
  pos, take, i: Integer;
begin
  Result := nil;
  if Length(CounterBlock) <> 16 then
      Exit;
  if not ZModAesInit(ctx, ZModTBytesToPtr(Key), Length(Key)) then
      Exit;
  CopyPtr(@CounterBlock[0], @ctr[0], 16);
  SetLength(Result, Length(Data));
  pos := 0;
  while pos < Length(Data) do
    begin
      ZModAesEncBlock(ctx, @ctr[0], @ks[0]);
      take := Length(Data) - pos;
      if take > 16 then
          take := 16;
      for i := 0 to take - 1 do
          Result[pos + i] := Data[pos + i] xor ks[i];
      inc(pos, take);
      ZModIncBE128(ctr);
    end;
  ZModSecureZero(@ctx, SizeOf(ctx));
  ZModSecureZero(@ks[0], SizeOf(ks));
  ZModSecureZero(@ctr[0], SizeOf(ctr));
  ZModSecureZero(@blk[0], SizeOf(blk));
end;

{ ============================================================================ }
{ Section 2: GHASH / POLYVAL field arithmetic                                   }
{ ============================================================================ }

type
  TZModU128 = record
    Hi: UInt64;
    Lo: UInt64;
  end;

  TZModGHashCtx = record
    H: TZModU128;
    Y: TZModU128;
    Rev: Boolean; // True = POLYVAL mode (byte-reversed GHASH, RFC 8452)
  end;

procedure ZModU128LoadBE(p: PByte; out v: TZModU128);
begin
  v.Hi := ZModLoadBE64(p);
  v.Lo := ZModLoadBE64(p + 8);
end;

procedure ZModU128StoreBE(p: PByte; const v: TZModU128);
begin
  ZModStoreBE64(p, v.Hi);
  ZModStoreBE64(p + 8, v.Lo);
end;

// Multiplication in GF(2^128) with the GCM polynomial x^128+x^7+x^2+x+1.
function ZModGHashMul(const X, H: TZModU128): TZModU128;
var
  Zhi, Zlo, Vhi, Vlo, Xhi, Xlo: UInt64;
  i: Integer;
  mask, lsb: UInt64;
begin
  Zhi := 0;
  Zlo := 0;
  Vhi := H.Hi;
  Vlo := H.Lo;
  Xhi := X.Hi;
  Xlo := X.Lo;
  for i := 0 to 63 do
    begin
      mask := 0 - (Xhi shr 63);
      Zhi := Zhi xor (Vhi and mask);
      Zlo := Zlo xor (Vlo and mask);
      lsb := Vlo and 1;
      Vlo := (Vlo shr 1) or (Vhi shl 63);
      Vhi := Vhi shr 1;
      if lsb <> 0 then
          Vhi := Vhi xor UInt64($E100000000000000);
      Xhi := (Xhi shl 1) or (Xlo shr 63);
      Xlo := Xlo shl 1;
    end;
  for i := 0 to 63 do
    begin
      mask := 0 - (Xhi shr 63);
      Zhi := Zhi xor (Vhi and mask);
      Zlo := Zlo xor (Vlo and mask);
      lsb := Vlo and 1;
      Vlo := (Vlo shr 1) or (Vhi shl 63);
      Vhi := Vhi shr 1;
      if lsb <> 0 then
          Vhi := Vhi xor UInt64($E100000000000000);
      Xhi := (Xhi shl 1) or (Xlo shr 63);
      Xlo := Xlo shl 1;
    end;
  Result.Hi := Zhi;
  Result.Lo := Zlo;
end;

// Multiply a GHASH element by x (== right shift one bit with 0xE1 reduction).
function ZModGHashMulX(const V: TZModU128): TZModU128;
var
  lsb: UInt64;
begin
  Result.Hi := V.Hi shr 1;
  Result.Lo := (V.Lo shr 1) or (V.Hi shl 63);
  lsb := V.Lo and 1;
  if lsb <> 0 then
      Result.Hi := Result.Hi xor UInt64($E100000000000000);
end;

procedure ZModReverseBlock16(p: PByte);
var
  tmp: array [0 .. 15] of Byte;
  i: Integer;
begin
  for i := 0 to 15 do
      tmp[i] := p[15 - i];
  CopyPtr(@tmp[0], p, 16);
end;

procedure ZModGHashInit(var Ctx: TZModGHashCtx; const HBlock: array of Byte; PolyvalMode: Boolean);
var
  tmp: array [0 .. 15] of Byte;
begin
  Ctx.Y.Hi := 0;
  Ctx.Y.Lo := 0;
  Ctx.Rev := PolyvalMode;
  if PolyvalMode then
    begin
      // H' = mulX_GHASH(ByteReverse(H))
      CopyPtr(@HBlock[0], @tmp[0], 16);
      ZModReverseBlock16(@tmp[0]);
      ZModU128LoadBE(@tmp[0], Ctx.H);
      Ctx.H := ZModGHashMulX(Ctx.H);
    end
  else
      ZModU128LoadBE(@HBlock[0], Ctx.H);
end;

procedure ZModGHashProcessBlock(var Ctx: TZModGHashCtx; Block: PByte);
var
  x: TZModU128;
  tmp: array [0 .. 15] of Byte;
begin
  if Ctx.Rev then
    begin
      CopyPtr(Block, @tmp[0], 16);
      ZModReverseBlock16(@tmp[0]);
      ZModU128LoadBE(@tmp[0], x);
    end
  else
      ZModU128LoadBE(Block, x);
  Ctx.Y.Hi := Ctx.Y.Hi xor x.Hi;
  Ctx.Y.Lo := Ctx.Y.Lo xor x.Lo;
  Ctx.Y := ZModGHashMul(Ctx.Y, Ctx.H);
end;

// Feed arbitrary bytes, zero-padding the final partial block.
procedure ZModGHashUpdateBytes(var Ctx: TZModGHashCtx; Data: PByte; Len: NativeInt);
var
  tmp: array [0 .. 15] of Byte;
  take: NativeInt;
begin
  if (Data = nil) or (Len <= 0) then
      Exit;
  while Len >= 16 do
    begin
      ZModGHashProcessBlock(Ctx, Data);
      inc(Data, 16);
      dec(Len, 16);
    end;
  if Len > 0 then
    begin
      FillPtr(@tmp[0], 16, 0);
      CopyPtr(Data, @tmp[0], NativeUInt(Len));
      ZModGHashProcessBlock(Ctx, @tmp[0]);
    end;
end;

procedure ZModGHashUpdateBlock(var Ctx: TZModGHashCtx; Block: PByte);
begin
  ZModGHashProcessBlock(Ctx, Block);
end;

procedure ZModGHashResult(const Ctx: TZModGHashCtx; OutBlock: PByte);
var
  tmp: TZModU128;
begin
  tmp := Ctx.Y;
  if Ctx.Rev then
    begin
      ZModU128StoreBE(@OutBlock^, tmp);
      ZModReverseBlock16(OutBlock);
    end
  else
      ZModU128StoreBE(OutBlock, tmp);
end;

{ ============================================================================ }
{ Section 3: AES-GCM (NIST SP 800-38D)                                          }
{ ============================================================================ }

procedure ZModGcmComputeJ0(const HBlock: array of Byte; Nonce: PByte; NonceLen: Integer; J0: PByte);
var
  g: TZModGHashCtx;
  lenBlock: array [0 .. 15] of Byte;
begin
  if NonceLen = 12 then
    begin
      CopyPtr(Nonce, J0, 12);
      J0[12] := 0;
      J0[13] := 0;
      J0[14] := 0;
      J0[15] := 1;
    end
  else
    begin
      ZModGHashInit(g, HBlock, False);
      ZModGHashUpdateBytes(g, Nonce, NonceLen);
      FillPtr(@lenBlock[0], 16, 0);
      ZModStoreBE64(@lenBlock[8], UInt64(NonceLen) * 8);
      ZModGHashUpdateBlock(g, @lenBlock[0]);
      ZModGHashResult(g, J0);
    end;
end;

// GCTR: encrypt/decrypt using AES-CTR with a 32-bit big-endian incremented counter.
procedure ZModGcmGctr(const AesCtx: TZModAesCtx; J0: PByte; InData: PByte; Len: NativeInt; OutData: PByte);
var
  ctr, ks: array [0 .. 15] of Byte;
  pos, take, i: Integer;
begin
  CopyPtr(J0, @ctr[0], 16);
  pos := 0;
  while pos < Len do
    begin
      ZModInc32BE(ctr);
      ZModAesEncBlock(AesCtx, @ctr[0], @ks[0]);
      take := Len - pos;
      if take > 16 then
          take := 16;
      for i := 0 to take - 1 do
          OutData[pos + i] := InData[pos + i] xor ks[i];
      inc(pos, take);
    end;
  ZModSecureZero(@ks[0], SizeOf(ks));
  ZModSecureZero(@ctr[0], SizeOf(ctr));
end;

procedure ZModGcmComputeTag(const AesCtx: TZModAesCtx; const HBlock: array of Byte; J0: PByte;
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
  ZModAesEncBlock(AesCtx, J0, @t[0]);
  for j := 0 to 15 do
      TagFull[j] := s[j] xor t[j];
  ZModSecureZero(@t[0], SizeOf(t));
  ZModSecureZero(@s[0], SizeOf(s));
end;

class function TModernCrypto.AES_GCM_Seal(const Key, Nonce, AAD, Plain: TBytes; TagLen: Integer; out Tag: TBytes): TBytes;
var
  aes: TZModAesCtx;
  zero, hblock, j0, tagFull: array [0 .. 15] of Byte;
  aadP, plainP: PByte;
begin
  Result := nil;
  Tag := nil;
  if (TagLen < 12) or (TagLen > 16) then
      Exit;
  if (Length(Key) <> 16) and (Length(Key) <> 24) and (Length(Key) <> 32) then
      Exit;
  if Length(Nonce) = 0 then
      Exit;
  if not ZModAesInit(aes, @Key[0], Length(Key)) then
      Exit;

  FillPtr(@zero[0], 16, 0);
  ZModAesEncBlock(aes, @zero[0], @hblock[0]);
  ZModGcmComputeJ0(hblock, @Nonce[0], Length(Nonce), @j0[0]);

  SetLength(Result, Length(Plain));
  aadP := ZModTBytesToPtr(AAD);
  plainP := ZModTBytesToPtr(Plain);
  if Length(Plain) > 0 then
      ZModGcmGctr(aes, @j0[0], plainP, Length(Plain), @Result[0]);

  ZModGcmComputeTag(aes, hblock, @j0[0], aadP, Length(AAD), ZModTBytesToPtr(Result), Length(Result), @tagFull[0]);
  SetLength(Tag, TagLen);
  CopyPtr(@tagFull[0], @Tag[0], TagLen);

  ZModSecureZero(@aes, SizeOf(aes));
  ZModSecureZero(@tagFull[0], SizeOf(tagFull));
  ZModSecureZero(@hblock[0], SizeOf(hblock));
end;

class function TModernCrypto.AES_GCM_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
var
  aes: TZModAesCtx;
  zero, hblock, j0, tagFull: array [0 .. 15] of Byte;
  aadP, cipherP: PByte;
begin
  Result := False;
  Plain := nil;
  if (Length(Tag) < 12) or (Length(Tag) > 16) then
      Exit;
  if (Length(Key) <> 16) and (Length(Key) <> 24) and (Length(Key) <> 32) then
      Exit;
  if Length(Nonce) = 0 then
      Exit;
  if not ZModAesInit(aes, @Key[0], Length(Key)) then
      Exit;

  FillPtr(@zero[0], 16, 0);
  ZModAesEncBlock(aes, @zero[0], @hblock[0]);
  ZModGcmComputeJ0(hblock, @Nonce[0], Length(Nonce), @j0[0]);

  aadP := ZModTBytesToPtr(AAD);
  cipherP := ZModTBytesToPtr(Cipher);
  ZModGcmComputeTag(aes, hblock, @j0[0], aadP, Length(AAD), cipherP, Length(Cipher), @tagFull[0]);
  if not ZModConstTimeEq(@tagFull[0], @Tag[0], Length(Tag)) then
    begin
      ZModSecureZero(@aes, SizeOf(aes));
      Exit;
    end;

  SetLength(Plain, Length(Cipher));
  if Length(Cipher) > 0 then
      ZModGcmGctr(aes, @j0[0], cipherP, Length(Cipher), @Plain[0]);

  ZModSecureZero(@aes, SizeOf(aes));
  ZModSecureZero(@tagFull[0], SizeOf(tagFull));
  ZModSecureZero(@hblock[0], SizeOf(hblock));
  Result := True;
end;

{ ============================================================================ }
{ Section 4: AES-GCM-SIV (RFC 8452)                                             }
{ ============================================================================ }

procedure ZModGcmSivDeriveKeys(const KeyCtx: TZModAesCtx; KeyLen: Integer; Nonce: PByte;
  out AuthKey, EncKey: TBytes);
var
  blk, outBlk: array [0 .. 15] of Byte;
  i: Integer;
  iLE: DWORD;
begin
  SetLength(AuthKey, 16);
  if KeyLen = 32 then
      SetLength(EncKey, 32)
  else
      SetLength(EncKey, 16);
  // Blocks 0..5: LE32(counter) ++ nonce ; take first 8 bytes of each AES output.
  for i := 0 to 5 do
    begin
      iLE := DWORD(i);
      blk[0] := Byte(iLE);
      blk[1] := Byte(iLE shr 8);
      blk[2] := Byte(iLE shr 16);
      blk[3] := Byte(iLE shr 24);
      CopyPtr(Nonce, @blk[4], 12);
      ZModAesEncBlock(KeyCtx, @blk[0], @outBlk[0]);
      case i of
        0: CopyPtr(@outBlk[0], @AuthKey[0], 8);
        1: CopyPtr(@outBlk[0], @AuthKey[8], 8);
        2: CopyPtr(@outBlk[0], @EncKey[0], 8);
        3: CopyPtr(@outBlk[0], @EncKey[8], 8);
        4: if KeyLen = 32 then
              CopyPtr(@outBlk[0], @EncKey[16], 8);
        5: if KeyLen = 32 then
              CopyPtr(@outBlk[0], @EncKey[24], 8);
      end;
    end;
  ZModSecureZero(@blk[0], SizeOf(blk));
  ZModSecureZero(@outBlk[0], SizeOf(outBlk));
end;

// Compute the AES-GCM-SIV tag over AAD and plaintext.
procedure ZModGcmSivTag(const EncCtx: TZModAesCtx; const AuthKey: TBytes; Nonce: PByte;
  AAD: PByte; AADLen: NativeInt; Plain: PByte; PlainLen: NativeInt; Tag: PByte);
var
  g: TZModGHashCtx;
  lenBlock, s: array [0 .. 15] of Byte;
  i: Integer;
begin
  ZModGHashInit(g, AuthKey, True);
  ZModGHashUpdateBytes(g, AAD, AADLen);
  ZModGHashUpdateBytes(g, Plain, PlainLen);
  // Little-endian bit lengths of AAD and plaintext.
  ZModStoreLE64(@lenBlock[0], UInt64(AADLen) * 8);
  ZModStoreLE64(@lenBlock[8], UInt64(PlainLen) * 8);
  ZModGHashUpdateBlock(g, @lenBlock[0]);
  ZModGHashResult(g, @s[0]);
  for i := 0 to 11 do
      s[i] := s[i] xor Nonce[i];
  s[15] := s[15] and $7F;
  ZModAesEncBlock(EncCtx, @s[0], Tag);
  ZModSecureZero(@s[0], SizeOf(s));
end;

// AES-GCM-SIV counter mode: increment low 32 bits as little-endian.
procedure ZModGcmSivCtrXor(const EncCtx: TZModAesCtx; InitialCounter: PByte; InData: PByte; Len: NativeInt; OutData: PByte);
var
  ctr, ks: array [0 .. 15] of Byte;
  pos, take, i: Integer;
begin
  CopyPtr(InitialCounter, @ctr[0], 16);
  pos := 0;
  while pos < Len do
    begin
      ZModAesEncBlock(EncCtx, @ctr[0], @ks[0]);
      take := Len - pos;
      if take > 16 then
          take := 16;
      for i := 0 to take - 1 do
          OutData[pos + i] := InData[pos + i] xor ks[i];
      inc(pos, take);
      ZModInc32LE(ctr);
    end;
  ZModSecureZero(@ctr[0], SizeOf(ctr));
  ZModSecureZero(@ks[0], SizeOf(ks));
end;

class function TModernCrypto.AES_GCM_SIV_Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes;
var
  keyCtx, encCtx: TZModAesCtx;
  authKey, encKey: TBytes;
  tbuf: array [0 .. 15] of Byte;
  ctr: array [0 .. 15] of Byte;
begin
  Result := nil;
  Tag := nil;
  if (Length(Key) <> 16) and (Length(Key) <> 32) then
      Exit;
  if Length(Nonce) <> 12 then
      Exit;
  if not ZModAesInit(keyCtx, @Key[0], Length(Key)) then
      Exit;
  ZModGcmSivDeriveKeys(keyCtx, Length(Key), @Nonce[0], authKey, encKey);
  if not ZModAesInit(encCtx, @encKey[0], Length(encKey)) then
      Exit;

  ZModGcmSivTag(encCtx, authKey, @Nonce[0], ZModTBytesToPtr(AAD), Length(AAD),
    ZModTBytesToPtr(Plain), Length(Plain), @tbuf[0]);
  SetLength(Tag, 16);
  CopyPtr(@tbuf[0], @Tag[0], 16);

  // Initial counter block is the tag with the most significant bit of the
  // last byte set to one.
  CopyPtr(@tbuf[0], @ctr[0], 16);
  ctr[15] := ctr[15] or $80;
  SetLength(Result, Length(Plain));
  if Length(Plain) > 0 then
      ZModGcmSivCtrXor(encCtx, @ctr[0], @Plain[0], Length(Plain), @Result[0]);

  ZModSecureZero(@keyCtx, SizeOf(keyCtx));
  ZModSecureZero(@encCtx, SizeOf(encCtx));
  ZModSecureZero(@tbuf[0], SizeOf(tbuf));
  ZModSecureZero(@ctr[0], SizeOf(ctr));
  if Length(authKey) > 0 then
      ZModSecureZero(@authKey[0], Length(authKey));
  if Length(encKey) > 0 then
      ZModSecureZero(@encKey[0], Length(encKey));
end;

class function TModernCrypto.AES_GCM_SIV_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
var
  keyCtx, encCtx: TZModAesCtx;
  authKey, encKey: TBytes;
  tbuf: array [0 .. 15] of Byte;
  ctr: array [0 .. 15] of Byte;
begin
  Result := False;
  Plain := nil;
  if (Length(Key) <> 16) and (Length(Key) <> 32) then
      Exit;
  if Length(Nonce) <> 12 then
      Exit;
  if Length(Tag) <> 16 then
      Exit;
  if not ZModAesInit(keyCtx, @Key[0], Length(Key)) then
      Exit;
  ZModGcmSivDeriveKeys(keyCtx, Length(Key), @Nonce[0], authKey, encKey);
  if not ZModAesInit(encCtx, @encKey[0], Length(encKey)) then
      Exit;

  CopyPtr(@Tag[0], @ctr[0], 16);
  ctr[15] := ctr[15] or $80;
  SetLength(Plain, Length(Cipher));
  if Length(Cipher) > 0 then
      ZModGcmSivCtrXor(encCtx, @ctr[0], @Cipher[0], Length(Cipher), @Plain[0]);

  ZModGcmSivTag(encCtx, authKey, @Nonce[0], ZModTBytesToPtr(AAD), Length(AAD),
    ZModTBytesToPtr(Plain), Length(Plain), @tbuf[0]);
  if not ZModConstTimeEq(@tbuf[0], @Tag[0], 16) then
    begin
      ZModSecureZero(@Plain[0], Length(Plain));
      SetLength(Plain, 0);
      Plain := nil;
      ZModSecureZero(@keyCtx, SizeOf(keyCtx));
      ZModSecureZero(@encCtx, SizeOf(encCtx));
      Exit;
    end;

  ZModSecureZero(@keyCtx, SizeOf(keyCtx));
  ZModSecureZero(@encCtx, SizeOf(encCtx));
  ZModSecureZero(@tbuf[0], SizeOf(tbuf));
  ZModSecureZero(@ctr[0], SizeOf(ctr));
  if Length(authKey) > 0 then
      ZModSecureZero(@authKey[0], Length(authKey));
  if Length(encKey) > 0 then
      ZModSecureZero(@encKey[0], Length(encKey));
  Result := True;
end;

{ ============================================================================ }
{ Section 5: ChaCha20 / Poly1305 / ChaCha20-Poly1305 (RFC 8439)                 }
{ ============================================================================ }

procedure ZModChaCha20Block(const Key: PByte; Nonce: PByte; Counter: DWORD; OutBlock: PByte);
var
  w, x: array [0 .. 15] of DWORD;
  i: Integer;

  procedure QR(a, b, c, d: Integer);
  begin
    x[a] := x[a] + x[b];
    x[d] := ZModRol32(x[d] xor x[a], 16);
    x[c] := x[c] + x[d];
    x[b] := ZModRol32(x[b] xor x[c], 12);
    x[a] := x[a] + x[b];
    x[d] := ZModRol32(x[d] xor x[a], 8);
    x[c] := x[c] + x[d];
    x[b] := ZModRol32(x[b] xor x[c], 7);
  end;

begin
  w[0] := $61707865;
  w[1] := $3320646E;
  w[2] := $79622D32;
  w[3] := $6B206574;
  for i := 0 to 7 do
      w[4 + i] := ZModLoadLE32(Key + i * 4);
  w[12] := Counter;
  w[13] := ZModLoadLE32(Nonce + 0);
  w[14] := ZModLoadLE32(Nonce + 4);
  w[15] := ZModLoadLE32(Nonce + 8);
  for i := 0 to 15 do
      x[i] := w[i];
  for i := 0 to 9 do
    begin
      QR(0, 4, 8, 12);
      QR(1, 5, 9, 13);
      QR(2, 6, 10, 14);
      QR(3, 7, 11, 15);
      QR(0, 5, 10, 15);
      QR(1, 6, 11, 12);
      QR(2, 7, 8, 13);
      QR(3, 4, 9, 14);
    end;
  for i := 0 to 15 do
      ZModStoreLE32(OutBlock + i * 4, x[i] + w[i]);
end;

class function TModernCrypto.ChaCha20_XOR(const Key, Nonce: TBytes; Counter: DWORD; const Data: TBytes): TBytes;
var
  ks: array [0 .. 63] of Byte;
  pos, take, i: Integer;
  ctr: DWORD;
begin
  Result := nil;
  if Length(Key) <> 32 then
      Exit;
  if Length(Nonce) <> 12 then
      Exit;
  SetLength(Result, Length(Data));
  pos := 0;
  ctr := Counter;
  while pos < Length(Data) do
    begin
      ZModChaCha20Block(@Key[0], @Nonce[0], ctr, @ks[0]);
      inc(ctr);
      take := Length(Data) - pos;
      if take > 64 then
          take := 64;
      for i := 0 to take - 1 do
          Result[pos + i] := Data[pos + i] xor ks[i];
      inc(pos, take);
    end;
  ZModSecureZero(@ks[0], SizeOf(ks));
end;

class function TModernCrypto.Poly1305_MAC(const Key, Data: TBytes): TBytes;
var
  r0, r1, r2, r3, r4, s1, s2, s3, s4: UInt64;
  h0, h1, h2, h3, h4: UInt64;
  d0, d1, d2, d3, d4, c: UInt64;
  g0, g1, g2, g3, g4, mask: UInt64;
  buf: array [0 .. 15] of Byte;
  pos, take: Integer;
  hibit: UInt64;
  outBuf: array [0 .. 15] of Byte;
  f: UInt64;
  w0, w1, w2, w3: DWORD;
begin
  Result := nil;
  if Length(Key) <> 32 then
      Exit;
  r0 := ZModLoadLE32(@Key[0]) and $3FFFFFF;
  r1 := (ZModLoadLE32(@Key[3]) shr 2) and $3FFFF03;
  r2 := (ZModLoadLE32(@Key[6]) shr 4) and $3FFC0FF;
  r3 := (ZModLoadLE32(@Key[9]) shr 6) and $3F03FFF;
  r4 := (ZModLoadLE32(@Key[12]) shr 8) and $00FFFFF;
  s1 := r1 * 5;
  s2 := r2 * 5;
  s3 := r3 * 5;
  s4 := r4 * 5;
  h0 := 0;
  h1 := 0;
  h2 := 0;
  h3 := 0;
  h4 := 0;

  pos := 0;
  while pos < Length(Data) do
    begin
      take := Length(Data) - pos;
      if take > 16 then
          take := 16;
      FillPtr(@buf[0], 16, 0);
      CopyPtr(@Data[pos], @buf[0], take);
      if take = 16 then
          hibit := UInt64(1) shl 24
      else
        begin
          buf[take] := 1;
          hibit := 0;
        end;
      h0 := h0 + (ZModLoadLE32(@buf[0]) and $3FFFFFF);
      h1 := h1 + ((ZModLoadLE32(@buf[3]) shr 2) and $3FFFFFF);
      h2 := h2 + ((ZModLoadLE32(@buf[6]) shr 4) and $3FFFFFF);
      h3 := h3 + ((ZModLoadLE32(@buf[9]) shr 6) and $3FFFFFF);
      h4 := h4 + ((ZModLoadLE32(@buf[12]) shr 8) or hibit);

      d0 := h0 * r0 + h1 * s4 + h2 * s3 + h3 * s2 + h4 * s1;
      d1 := h0 * r1 + h1 * r0 + h2 * s4 + h3 * s3 + h4 * s2;
      d2 := h0 * r2 + h1 * r1 + h2 * r0 + h3 * s4 + h4 * s3;
      d3 := h0 * r3 + h1 * r2 + h2 * r1 + h3 * r0 + h4 * s4;
      d4 := h0 * r4 + h1 * r3 + h2 * r2 + h3 * r1 + h4 * r0;

      c := d0 shr 26;
      h0 := d0 and $3FFFFFF;
      d1 := d1 + c;
      c := d1 shr 26;
      h1 := d1 and $3FFFFFF;
      d2 := d2 + c;
      c := d2 shr 26;
      h2 := d2 and $3FFFFFF;
      d3 := d3 + c;
      c := d3 shr 26;
      h3 := d3 and $3FFFFFF;
      d4 := d4 + c;
      c := d4 shr 26;
      h4 := d4 and $3FFFFFF;
      h0 := h0 + c * 5;
      c := h0 shr 26;
      h0 := h0 and $3FFFFFF;
      h1 := h1 + c;
      inc(pos, take);
    end;

  // Final carry propagation.
  c := h1 shr 26;
  h1 := h1 and $3FFFFFF;
  h2 := h2 + c;
  c := h2 shr 26;
  h2 := h2 and $3FFFFFF;
  h3 := h3 + c;
  c := h3 shr 26;
  h3 := h3 and $3FFFFFF;
  h4 := h4 + c;
  c := h4 shr 26;
  h4 := h4 and $3FFFFFF;
  h0 := h0 + c * 5;
  c := h0 shr 26;
  h0 := h0 and $3FFFFFF;
  h1 := h1 + c;

  // Compute h + 5 - 2^130 and select it if it is non-negative.
  g0 := h0 + 5;
  c := g0 shr 26;
  g0 := g0 and $3FFFFFF;
  g1 := h1 + c;
  c := g1 shr 26;
  g1 := g1 and $3FFFFFF;
  g2 := h2 + c;
  c := g2 shr 26;
  g2 := g2 and $3FFFFFF;
  g3 := h3 + c;
  c := g3 shr 26;
  g3 := g3 and $3FFFFFF;
  g4 := h4 + c - (UInt64(1) shl 26);

  mask := (g4 shr 63) - 1;
  g0 := g0 and mask;
  g1 := g1 and mask;
  g2 := g2 and mask;
  g3 := g3 and mask;
  g4 := g4 and mask;
  mask := not mask;
  h0 := (h0 and mask) or g0;
  h1 := (h1 and mask) or g1;
  h2 := (h2 and mask) or g2;
  h3 := (h3 and mask) or g3;
  h4 := (h4 and mask) or g4;

  // Assemble into 32-bit words and add s (key[16..31]).
  w0 := DWORD((h0 or (h1 shl 26)) and $FFFFFFFF);
  w1 := DWORD(((h1 shr 6) or (h2 shl 20)) and $FFFFFFFF);
  w2 := DWORD(((h2 shr 12) or (h3 shl 14)) and $FFFFFFFF);
  w3 := DWORD(((h3 shr 18) or (h4 shl 8)) and $FFFFFFFF);

  f := UInt64(w0) + ZModLoadLE32(@Key[16]);
  w0 := DWORD(f);
  f := (f shr 32) + UInt64(w1) + ZModLoadLE32(@Key[20]);
  w1 := DWORD(f);
  f := (f shr 32) + UInt64(w2) + ZModLoadLE32(@Key[24]);
  w2 := DWORD(f);
  f := (f shr 32) + UInt64(w3) + ZModLoadLE32(@Key[28]);
  w3 := DWORD(f);

  ZModStoreLE32(@outBuf[0], w0);
  ZModStoreLE32(@outBuf[4], w1);
  ZModStoreLE32(@outBuf[8], w2);
  ZModStoreLE32(@outBuf[12], w3);
  SetLength(Result, 16);
  CopyPtr(@outBuf[0], @Result[0], 16);
  ZModSecureZero(@outBuf[0], SizeOf(outBuf));
  ZModSecureZero(@buf[0], SizeOf(buf));
end;

// Build the RFC 8439 Poly1305 input:
// AAD || pad16(AAD) || Cipher || pad16(Cipher) || LE64(len AAD) || LE64(len Cipher)
function ZModChaChaPolyMacData(const AAD, Cipher: TBytes): TBytes;
var
  aadLen, cLen, padA, padC, pos: Integer;
begin
  aadLen := Length(AAD);
  cLen := Length(Cipher);
  padA := (16 - (aadLen mod 16)) mod 16;
  padC := (16 - (cLen mod 16)) mod 16;
  SetLength(Result, aadLen + padA + cLen + padC + 16);
  FillPtr(@Result[0], Length(Result), 0);
  pos := 0;
  if aadLen > 0 then
    begin
      CopyPtr(@AAD[0], @Result[0], aadLen);
      inc(pos, aadLen + padA);
    end;
  if cLen > 0 then
    begin
      CopyPtr(@Cipher[0], @Result[pos], cLen);
      inc(pos, cLen + padC);
    end;
  ZModStoreLE64(@Result[pos], UInt64(aadLen));
  ZModStoreLE64(@Result[pos + 8], UInt64(cLen));
end;

class function TModernCrypto.ChaCha20_Poly1305_Seal(const Key, Nonce, AAD, Plain: TBytes; out Tag: TBytes): TBytes;
var
  block0, ks: array [0 .. 63] of Byte;
  polyKey: TBytes;
  macBuf: TBytes;
  pos, take, i: Integer;
  ctr: DWORD;
begin
  Result := nil;
  Tag := nil;
  if Length(Key) <> 32 then
      Exit;
  if Length(Nonce) <> 12 then
      Exit;

  ZModChaCha20Block(@Key[0], @Nonce[0], 0, @block0[0]);
  SetLength(polyKey, 32);
  CopyPtr(@block0[0], @polyKey[0], 32);

  SetLength(Result, Length(Plain));
  pos := 0;
  ctr := 1;
  while pos < Length(Plain) do
    begin
      ZModChaCha20Block(@Key[0], @Nonce[0], ctr, @ks[0]);
      inc(ctr);
      take := Length(Plain) - pos;
      if take > 64 then
          take := 64;
      for i := 0 to take - 1 do
          Result[pos + i] := Plain[pos + i] xor ks[i];
      inc(pos, take);
    end;

  macBuf := ZModChaChaPolyMacData(AAD, Result);
  Tag := TModernCrypto.Poly1305_MAC(polyKey, macBuf);

  ZModSecureZero(@block0[0], SizeOf(block0));
  ZModSecureZero(@ks[0], SizeOf(ks));
  if Length(polyKey) > 0 then
      ZModSecureZero(@polyKey[0], Length(polyKey));
  if Length(macBuf) > 0 then
      ZModSecureZero(@macBuf[0], Length(macBuf));
end;

class function TModernCrypto.ChaCha20_Poly1305_Open(const Key, Nonce, AAD, Tag, Cipher: TBytes; out Plain: TBytes): Boolean;
var
  block0, ks: array [0 .. 63] of Byte;
  polyKey, macBuf: TBytes;
  pos, take, i: Integer;
  ctr: DWORD;
  expected: TBytes;
begin
  Result := False;
  Plain := nil;
  if Length(Key) <> 32 then
      Exit;
  if Length(Nonce) <> 12 then
      Exit;
  if Length(Tag) <> 16 then
      Exit;

  ZModChaCha20Block(@Key[0], @Nonce[0], 0, @block0[0]);
  SetLength(polyKey, 32);
  CopyPtr(@block0[0], @polyKey[0], 32);
  macBuf := ZModChaChaPolyMacData(AAD, Cipher);
  expected := TModernCrypto.Poly1305_MAC(polyKey, macBuf);
  if (Length(expected) <> 16) or not ZModConstTimeEq(@expected[0], @Tag[0], 16) then
    begin
      ZModSecureZero(@block0[0], SizeOf(block0));
      if Length(polyKey) > 0 then
          ZModSecureZero(@polyKey[0], Length(polyKey));
      if Length(macBuf) > 0 then
          ZModSecureZero(@macBuf[0], Length(macBuf));
      if Length(expected) > 0 then
          ZModSecureZero(@expected[0], Length(expected));
      Exit;
    end;

  SetLength(Plain, Length(Cipher));
  pos := 0;
  ctr := 1;
  while pos < Length(Cipher) do
    begin
      ZModChaCha20Block(@Key[0], @Nonce[0], ctr, @ks[0]);
      inc(ctr);
      take := Length(Cipher) - pos;
      if take > 64 then
          take := 64;
      for i := 0 to take - 1 do
          Plain[pos + i] := Cipher[pos + i] xor ks[i];
      inc(pos, take);
    end;

  ZModSecureZero(@block0[0], SizeOf(block0));
  ZModSecureZero(@ks[0], SizeOf(ks));
  if Length(polyKey) > 0 then
      ZModSecureZero(@polyKey[0], Length(polyKey));
  if Length(macBuf) > 0 then
      ZModSecureZero(@macBuf[0], Length(macBuf));
  if Length(expected) > 0 then
      ZModSecureZero(@expected[0], Length(expected));
  Result := True;
end;

{$IFDEF RangeCheck}{$R+}{$ENDIF}
{$IFDEF OverflowCheck}{$Q+}{$ENDIF}