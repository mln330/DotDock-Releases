#!/usr/bin/env python3
"""Host tests: only generated QA public key + in-memory ephemeral signatures."""
import importlib.util
from pathlib import Path
import tempfile, unittest
from cryptography.hazmat.primitives import hashes,serialization
from cryptography.hazmat.primitives.asymmetric import rsa,padding

p=Path(__file__).resolve().parents[2]/"tools"/"dotdock_ota_release.py"
spec=importlib.util.spec_from_file_location("release",p)
r=importlib.util.module_from_spec(spec); spec.loader.exec_module(r)

REPO="example/DotDock-Releases"

def fake_image():
    data=bytearray(8192)
    data[:2]=b"\xe9\x01"
    data[12:14]=(9).to_bytes(2,"little")
    data[32:36]=(0xabcd5432).to_bytes(4,"little")
    data[48:59]=b"dd12-1.0.1\0"
    data[80:85]=b"wisp\0"
    data[288:292]=(0x42505357).to_bytes(4,"little")
    data[292:294]=b"\x01\x00"
    board=r.BOARD.encode()
    data[296:296+len(board)]=board
    return bytes(data)

class ReleaseTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.key=rsa.generate_private_key(public_exponent=65537,key_size=3072)
    def test_canonical(self):
        data=fake_image()
        seq,ver=r.parse_header(data)
        self.assertEqual((seq,ver),(12,"dd12-1.0.1"))
        body=r.canonical(data,REPO)
        self.assertTrue(body.startswith(b"DOTDOCK-OTA-1\nboard=lcdwiki_es3c35p\nfeed=example/DotDock-Releases\nsequence=12\nversion=dd12-1.0.1\nsize=8192\n"))
    def test_dual_feeds(self):
        data=fake_image()
        primary="example-owner/DotDock"
        backup="example-owner/DotDock-Releases"
        self.assertIn(b"feed=example-owner/DotDock\n",r.canonical(data,primary))
        self.assertIn(b"feed=example-owner/DotDock-Releases\n",r.canonical(data,backup))
        from types import SimpleNamespace
        from unittest.mock import patch
        for reviewed,visibility,allowed in [(False,"PUBLIC",False),(True,"PRIVATE",False),(True,"PUBLIC",True)]:
            args=SimpleNamespace(repo=primary,confirm_public_release_repo=primary,source_history_reviewed=reviewed)
            info={"visibility":visibility,"nameWithOwner":primary,"isFork":False}
            with patch.object(r.subprocess,"run",return_value=SimpleNamespace(returncode=0,stdout=__import__("json").dumps(info))) as call:
                if allowed:r.approved_public_repo(args)
                else:
                    with self.assertRaises(r.ReleaseError):r.approved_public_repo(args)
                if not reviewed:call.assert_not_called()
    def test_signing(self):
        data=fake_image()
        body=r.canonical(data,REPO)
        sig=self.key.sign(body,padding.PKCS1v15(),hashes.SHA256())
        blob=body+b"signature="+sig.hex().encode()+b"\n"
        with tempfile.TemporaryDirectory() as td:
            key=Path(td)/"pub.pem"
            key.write_bytes(self.key.public_key().public_bytes(serialization.Encoding.PEM,serialization.PublicFormat.SubjectPublicKeyInfo))
            r.verify_manifest_blob(blob,data,key,REPO)
            for wrong in [blob+b"\n",blob.replace(b"sequence=12",b"sequence=13"),blob[:-3]+b"ff\n",blob.replace(b"signature=",b"signed=")]:
                with self.assertRaises(r.ReleaseError):r.verify_manifest_blob(wrong,data,key,REPO)
            with self.assertRaises(r.ReleaseError):r.verify_manifest_blob(blob,data[:-1]+b"x",key,REPO)
            with self.assertRaises(r.ReleaseError):r.verify_manifest_blob(blob,data,key,"example/Other-Releases")
            key.write_bytes(b"-----BEGIN PRIVATE KEY-----\nTEXT\n-----END PRIVATE KEY-----")
            with self.assertRaises(r.ReleaseError):r.safe_public_key(key)
    def test_wrong_image(self):
        data=fake_image()
        for bad in [data[:-1],b"x"+data[1:],data[:12]+b"\x00\x00"+data[14:],data[:296]+b"other"+data[301:]]:
            with self.assertRaises(r.ReleaseError):r.parse_header(bad)
    def test_privacy(self):
        with self.assertRaises(r.ReleaseError):r.guard_public(b"https://demo-private.chatgpt.site\0")
        with self.assertRaises(r.ReleaseError):r.guard_public(b"-----BEGIN RSA PRIVATE KEY-----\n"+b"A"*128+b"\n")
        r.guard_public(b"https://github.com/example/release")
if __name__=="__main__":unittest.main(verbosity=2)
