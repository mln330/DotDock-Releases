"""One-shot phone raw audio receiver; no listener, storage, credential or network access.
A trusted, separately authenticated caller issues a grant only after owner/device confirmation.
"""
from dataclasses import dataclass
import hashlib, re, threading, time
from cryptography.hazmat.primitives import hashes,serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from voice_engine import decode
hexstr=lambda x,n:isinstance(x,str) and len(x)==n and re.fullmatch(r"[a-f0-9]+",x) is not None
def millis():return int(time.time()*1000)
class GrantError(Exception): pass
@dataclass(frozen=True)
class Binding:
    origin:str
    scope:str
    owner:str
    device:str
    revision:int
    grant:str
    expires:int
    def context(self):return "\n".join(map(str,(self.origin,self.scope,self.owner,self.device,self.grant,self.expires)))
class OneShot:
    def __init__(self,binding,key,now=millis):
        if not (binding.origin.startswith("https://") and hexstr(binding.scope,32) and hexstr(binding.owner,64) and hexstr(binding.device,32) and binding.revision>=3 and hexstr(binding.grant,32) and 0<binding.expires-now()<=300000):raise GrantError()
        self._binding=binding;self._key=key;self._now=now;self._lock=threading.Lock();self._used=False
    def public_offer(self):
        b=self._binding
        return {"origin":b.origin,"scope":b.scope,"owner":b.owner,"box":b.device,"grant":b.grant,"expires":b.expires,"recipient":self._key.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint).hex()}
    def revoke(self):
        with self._lock:self._used=True;self._key=None
    def receive(self,binding,meta,ciphertext,active):
        # active must query trusted owner/pairing revision/expiry, not client assertion.
        b=self._binding
        with self._lock:
            if self._used or b!=binding or self._now()>=b.expires or not active(b):raise GrantError()
            if not(isinstance(meta,dict) and set(meta)=={"grant","epk","iv","length"} and meta["grant"]==b.grant and hexstr(meta["epk"],130) and meta["epk"].startswith("04") and hexstr(meta["iv"],24) and type(meta["length"]) is int and 3244<=meta["length"]<=320044 and meta["length"]%2==0 and isinstance(ciphertext,bytes) and len(ciphertext)==meta["length"]+16):raise GrantError()
            # Burn on first syntactically valid, actively authorized submission.
            self._used=True;key=self._key;self._key=None
        plain=None
        try:
            context=b.context()
            remote=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),bytes.fromhex(meta["epk"]))
            shared=key.exchange(ec.ECDH(),remote)
            aes=HKDF(hashes.SHA256(),32,bytes.fromhex(b.grant),("dotdock/phone-raw/v1\n"+context).encode()).derive(shared)
            aad="\n".join(["dotdock/phone-raw/v1",context,meta["epk"],meta["iv"],str(meta["length"])]).encode()
            plain=bytearray(AESGCM(aes).decrypt(bytes.fromhex(meta["iv"]),ciphertext,aad))
            decode(plain)
            if self._now()>=b.expires or not active(b):raise GrantError()
            return plain
        except Exception:
            if plain is not None:plain[:]=b'\0'*len(plain)
            raise GrantError() from None
