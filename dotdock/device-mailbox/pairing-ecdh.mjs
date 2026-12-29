// Offline pairing reference. No real QR, accounts, devices or network.
// P-256 public key exchange; separate one-time pairing ID; owner/device confirmation required.
import {createECDH,createHash,createHmac,hkdfSync,randomBytes,timingSafeEqual} from 'node:crypto';
import {keysFromEnrollment} from './opaque-status.mjs';
// Enrollment offers last five minutes; this does not extend request TTL.
const PAIR_OFFER_TTL_MS=300000;
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s);
const sha=s=>createHash('sha256').update(s).digest();
function generate(){
 const ecdh=createECDH('prime256v1');const publicKey=ecdh.generateKeys('hex','uncompressed');
 return {ecdh,publicKey};
}
function deviceOffer(now=Date.now()){
 const {ecdh,publicKey}=generate(),pairId=randomBytes(16).toString('hex');
 return {privateKey:ecdh,qr:{version:1,pairId,devicePublicKey:publicKey,expires:now+PAIR_OFFER_TTL_MS}};
}
function ownerOffer(qr,verifiedOwnerScope,now=Date.now()){
 // Caller must authenticate exact owner before supplying their opaque scope.
 if(qr?.version!==1||!hex(qr.pairId,32)||!hex(qr.devicePublicKey,130)||!qr.devicePublicKey.startsWith('04')||
    !Number.isSafeInteger(qr.expires)||qr.expires<=now||qr.expires-now>PAIR_OFFER_TTL_MS||!hex(verifiedOwnerScope,64))throw Error('invalid offer');
 const {ecdh,publicKey}=generate();
 return {privateKey:ecdh,response:{version:1,pairId:qr.pairId,devicePublicKey:qr.devicePublicKey,serverPublicKey:publicKey,ownerScope:verifiedOwnerScope,expires:qr.expires}};
}
function derive(ecdh,role,offer,response,now=Date.now()){
 if(!response||response.version!==1||response.pairId!==offer.pairId||
    response.devicePublicKey!==offer.devicePublicKey||response.expires!==offer.expires||response.expires<=now||
    !hex(response.serverPublicKey,130)||!response.serverPublicKey.startsWith('04')||!hex(response.ownerScope,64))throw Error('invalid response');
 const own=role==='device'?response.devicePublicKey:role==='owner'?response.serverPublicKey:null;
 if(!own||ecdh.getPublicKey('hex','uncompressed')!==own)throw Error('identity mismatch');
 const peer=role==='device'?response.serverPublicKey:response.devicePublicKey;
 const shared=ecdh.computeSecret(Buffer.from(peer,'hex'));
 const transcript=JSON.stringify([1,response.pairId,response.devicePublicKey,response.serverPublicKey,response.ownerScope,response.expires]);
 const seed=Buffer.from(hkdfSync('sha256',shared,sha(transcript),'dotdock/pairing/seed/v1',32));
 const sasKey=Buffer.from(hkdfSync('sha256',shared,sha(transcript),'dotdock/pairing/sas/v1',32));
 const sas=String(createHmac('sha256',sasKey).update(transcript).digest().readUInt32BE(0)%1000000).padStart(6,'0');
 const keys=keysFromEnrollment(seed,response.pairId);
 shared.fill(0);seed.fill(0);sasKey.fill(0);
 return {sas,keys,transcriptHash:sha(transcript).toString('hex')};
}
function confirmPairing(device,owner,confirmedDeviceCode,confirmedOwnerCode){
 // Conceptual gate: production confirmations must be separately authenticated and rate-limited.
 if(!/^[0-9]{6}$/.test(confirmedDeviceCode)||!(/^[0-9]{6}$/.test(confirmedOwnerCode))||
    confirmedDeviceCode!==device.sas||confirmedOwnerCode!==owner.sas||
    device.sas!==owner.sas||device.transcriptHash!==owner.transcriptHash||
    !timingSafeEqual(device.keys.status,owner.keys.status))throw Error('pairing confirmation failed');
 return {paired:true,box:device.keys.box};
}
export {deviceOffer,ownerOffer,derive,confirmPairing};
