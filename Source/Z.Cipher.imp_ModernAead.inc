{
 * ============================================================================
 * Z.Cipher.imp_ModernAead.inc
 *
 * Unified ICryptoAead dispatcher.  Every supported AEAD exposes a 16-byte
 * tag and the standard nonce size of its construction:
 *   - AES-128/192/256-GCM : 16 / 24 / 32-byte key, 12-byte nonce
 *   - AES-128/256-GCM-SIV : 16 / 32-byte key, 12-byte nonce
 *   - ChaCha20-Poly1305   : 32-byte key, 12-byte nonce
 *   - Ascon-AEAD128       : 16-byte key, 16-byte nonce
 *   - SM4-GCM             : 16-byte key, 12-byte nonce
 * Wrong key or nonce sizes are rejected; nothing is silently truncated.
 * ============================================================================
 *}

constructor TModernAead.Create(Alg: TCryptoAlgId);
begin
  inherited Create;
  FAlg := Alg;
end;

function TModernAead.Seal(const Key, Nonce, AAD, Plain: TBytes;
  out Tag: TBytes): TBytes;
begin
  Result := nil;
  Tag := nil;
  case FAlg of
    caAES128GCM:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_Seal(Key, Nonce, AAD, Plain, 16, Tag);
      end;
    caAES192GCM:
      begin
        if (Length(Key) <> 24) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_Seal(Key, Nonce, AAD, Plain, 16, Tag);
      end;
    caAES256GCM:
      begin
        if (Length(Key) <> 32) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_Seal(Key, Nonce, AAD, Plain, 16, Tag);
      end;
    caAES128GCMSIV:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_SIV_Seal(Key, Nonce, AAD, Plain, Tag);
      end;
    caAES256GCMSIV:
      begin
        if (Length(Key) <> 32) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_SIV_Seal(Key, Nonce, AAD, Plain, Tag);
      end;
    caChaCha20Poly1305:
      begin
        if (Length(Key) <> 32) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.ChaCha20_Poly1305_Seal(Key, Nonce, AAD,
          Plain, Tag);
      end;
    caAsconAEAD128:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 16) then
            Exit;
        Result := TModernCrypto.Ascon_AEAD128_Seal(Key, Nonce, AAD, Plain,
          Tag);
      end;
    caSM4GCM:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.SM4_GCM_Seal(Key, Nonce, AAD, Plain, 16, Tag);
      end;
  end;
  if Length(Tag) <> 16 then
    begin
      Result := nil;
      Tag := nil;
    end;
end;

function TModernAead.Open(const Key, Nonce, AAD, Tag, Cipher: TBytes;
  out Plain: TBytes): Boolean;
begin
  Plain := nil;
  Result := False;
  if Length(Tag) <> 16 then
      Exit;
  case FAlg of
    caAES128GCM:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_Open(Key, Nonce, AAD, Tag, Cipher,
          Plain);
      end;
    caAES192GCM:
      begin
        if (Length(Key) <> 24) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_Open(Key, Nonce, AAD, Tag, Cipher,
          Plain);
      end;
    caAES256GCM:
      begin
        if (Length(Key) <> 32) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_Open(Key, Nonce, AAD, Tag, Cipher,
          Plain);
      end;
    caAES128GCMSIV:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_SIV_Open(Key, Nonce, AAD, Tag,
          Cipher, Plain);
      end;
    caAES256GCMSIV:
      begin
        if (Length(Key) <> 32) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.AES_GCM_SIV_Open(Key, Nonce, AAD, Tag,
          Cipher, Plain);
      end;
    caChaCha20Poly1305:
      begin
        if (Length(Key) <> 32) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.ChaCha20_Poly1305_Open(Key, Nonce, AAD, Tag,
          Cipher, Plain);
      end;
    caAsconAEAD128:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 16) then
            Exit;
        Result := TModernCrypto.Ascon_AEAD128_Open(Key, Nonce, AAD, Tag,
          Cipher, Plain);
      end;
    caSM4GCM:
      begin
        if (Length(Key) <> 16) or (Length(Nonce) <> 12) then
            Exit;
        Result := TModernCrypto.SM4_GCM_Open(Key, Nonce, AAD, Tag, Cipher,
          Plain);
      end;
  end;
  if not Result then
      Plain := nil;
end;

class function TModernCrypto.CreateAead(Alg: TCryptoAlgId): ICryptoAead;
begin
  Result := nil;
  case Alg of
    caAES128GCM, caAES192GCM, caAES256GCM,
    caAES128GCMSIV, caAES256GCMSIV,
    caChaCha20Poly1305, caAsconAEAD128, caSM4GCM:
      Result := TModernAead.Create(Alg);
  end;
end;