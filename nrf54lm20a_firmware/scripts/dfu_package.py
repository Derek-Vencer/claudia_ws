#!/usr/bin/env python3
"""Local-only P-256 key/public header and signed USB update packaging.
No private key, programming operation, or generated customer map in the repo.
"""
import hashlib
import pathlib
import struct
import subprocess
import sys

TARGET = 0x4C4D3230
CAPACITY = 512 * 1024
ROOT = pathlib.Path(__file__).resolve().parents[1]

def version(value):
    parts = tuple(int(x) for x in value.strip().split("."))
    if len(parts) != 4 or any(not 0 <= x <= 255 for x in parts):
        raise ValueError("Use four version components, 0..255")
    return parts

def release(v):
    return int.from_bytes(bytes(version(v)), "big")

def load_key(path):
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    path = pathlib.Path(path).resolve(strict=True)
    # The workspace and SDK are source trees; never take the public sample key.
    if path.is_relative_to(ROOT.parent) or path.is_relative_to(pathlib.Path.cwd().resolve()):
        raise ValueError("Use a dedicated private PEM outside the project and SDK")
    if path.stat().st_mode & 0o077:
        raise ValueError("Restrict the private PEM permissions (chmod 600)")
    k = serialization.load_pem_private_key(path.read_bytes(), password=None)
    if not isinstance(k, ec.EllipticCurvePrivateKey) or not isinstance(k.curve, ec.SECP256R1):
        raise ValueError("Expected a private P-256 key")
    return k

def public_header(key, out):
    from cryptography.hazmat.primitives import serialization
    pub = load_key(key).public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
    pathlib.Path(out).write_text("static const uint8_t kdf_public_key[65] = {" +
        ",".join(f"0x{v:02x}" for v in pub) + "};\n", encoding="ascii")
    print("Public key SHA256:", hashlib.sha256(pub).hexdigest())

def image_header(data, v):
    if len(data) < 32:
        raise ValueError("Short MCUboot image")
    magic, load, hdr, prot, size, flags, major, minor, rev, build = struct.unpack_from("<IIHHIIBBHI", data)
    if magic != 0x96F3B83D or hdr < 32 or hdr + size + prot + 4 > len(data) or (major, minor, rev, build) != version(v):
        raise ValueError("Invalid MCUboot image header/version")
    if flags != 0:
        raise ValueError("Only unencrypted, uncompressed slot0 images supported")
    return hdr

def make_package(k, image, v):
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec, utils
    image_header(image, v)
    if not 0 < len(image) <= CAPACITY:
        raise ValueError("Image exceeds conservative USB DFU capacity")
    r = release(v)
    header = struct.pack("<4sIIII32s", b"KDF1", TARGET, len(image), r, r, hashlib.sha256(image).digest())
    sig = k.sign(header, ec.ECDSA(hashes.SHA256()))
    k.public_key().verify(sig, header, ec.ECDSA(hashes.SHA256()))
    a,b = utils.decode_dss_signature(sig)
    return header + a.to_bytes(32,"big") + b.to_bytes(32,"big") + image

def config(path):
    result = {}
    for line in pathlib.Path(path).read_text().splitlines():
        if line.startswith("CONFIG_") and "=" in line:
            k,v = line.split("=",1)
            result[k] = v.strip('"')
    return result

def build_package(key, directory, v):
    from intelhex import IntelHex
    k = load_key(key)
    dest = pathlib.Path(directory).resolve(strict=True)
    app = dest / "custom_usb_enum" / "zephyr"
    boot = dest / "mcuboot" / "zephyr"
    ac, bc = config(app/".config"), config(boot/".config")
    required_app = ["CONFIG_BOOTLOADER_MCUBOOT","CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_OFFSET",
                    "CONFIG_USE_DT_CODE_PARTITION","CONFIG_PSA_CRYPTO","CONFIG_MCUBOOT_GENERATE_CONFIRMED_IMAGE"]
    required_boot = ["CONFIG_BOOT_SWAP_USING_OFFSET","CONFIG_BOOT_SIGNATURE_TYPE_ECDSA_P256","CONFIG_BOOT_VALIDATE_SLOT0"]
    if any(ac.get(x)!="y" for x in required_app) or any(bc.get(x)!="y" for x in required_boot):
        raise ValueError("Unexpected app/MCUboot configuration")
    for cfg in (ac,bc):
        if cfg.get("CONFIG_SOC_FLASH_NRF_RRAM_UICR")=="y" or cfg.get("CONFIG_MCUBOOT_HW_DOWNGRADE_PREVENTION")=="y":
            raise ValueError("UICR / hardware counters must stay disabled")
    if ac.get("CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION") != ".".join(map(str,version(v)[:3]))+"+"+str(version(v)[3]):
        raise ValueError("Signing version mismatch")
    for cfg, name in ((ac,"CONFIG_MCUBOOT_SIGNATURE_KEY_FILE"),(bc,"CONFIG_BOOT_SIGNATURE_KEY_FILE")):
        if not cfg.get(name) or pathlib.Path(cfg[name]).resolve()!=pathlib.Path(key).resolve():
            raise ValueError("Signing key mismatch: "+name)
    signed = app / "zephyr.signed.bin"
    confirmed = app / "zephyr.signed.confirmed.bin"
    imgtool = pathlib.Path.cwd() / "bootloader/mcuboot/scripts/imgtool.py"
    for file in (signed,confirmed):
        subprocess.run([sys.executable,str(imgtool),"verify","-k",str(key),str(file)],check=True)
        image_header(file.read_bytes(),v)
    image = signed.read_bytes()
    package = make_package(k,image,v)
    bh,ah = IntelHex(str(boot/"zephyr.hex")),IntelHex(str(app/"zephyr.signed.confirmed.hex"))
    if not bh.segments() or not ah.segments():
        raise ValueError("Empty bootstrap image")
    for hx,lo,hi in ((bh,0,0xf800),(ah,0x10000,0x102000)):
        if any(a<lo or b>hi for a,b in hx.segments()):
            raise ValueError("HEX outside approved boot/primary range")
    if ah.minaddr()!=0x10000 or bh.minaddr()!=0:
        raise ValueError("Unexpected boot vector / image header address")
    cb=confirmed.read_bytes()
    if len(cb)>0xf2000 or bytes(ah.tobinarray(start=0x10000,size=len(cb)))!=cb:
        raise ValueError("Confirmed BIN/HEX mismatch")
    bh.merge(ah,overlap="error")
    out=dest/"usb_dfu"
    out.mkdir(exist_ok=True)
    kp=out/f"keyboard_v{v}.kdf"
    hp=out/f"bootstrap_v{v}.hex"
    kp.write_bytes(package);bh.write_hex_file(str(hp))
    print("COMPILE-TEST ONLY. Review .config, DTS and bootstrap before PCBA use.")
    print("USB package:",kp,"bytes:",len(package),"SHA256:",hashlib.sha256(package).hexdigest())
    print("Initial J-Link bootstrap:",hp,"ranges:",bh.segments())
    print("No storage, secondary, UICR or OTP addresses in bootstrap.")

def main():
    args=sys.argv[1:]
    if len(args)==3 and args[0]=="public":
        public_header(*args[1:])
    elif len(args)==3 and args[0]=="version":
        if release(args[1])<release(args[2]):
            raise ValueError("Test version must not be older than source version")
    elif len(args)==4 and args[0]=="build":
        build_package(*args[1:])
    else:
        raise SystemExit("public KEY HEADER | version VERSION BASE | build KEY BUILD_ROOT VERSION")

if __name__=="__main__":
    main()
