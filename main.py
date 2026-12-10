import asyncio
import re
import shutil
import uuid
import zipfile
from pathlib import Path
from urllib.parse import unquote, urlparse

import aiofiles
import aiohttp
from maxrubika import Shad
from maxrubika.client.filters import IsMe

SHAD_SESSION = "mySession"
SHAD_USER_GUID = "u0RekM0160b615605bdb980a9e4c1e21"

DOWNLOAD_DIR = Path("maxrubika_transfer")
PART_SIZE = 100 * 1024 * 1024
BUFFER_SIZE = 8 * 1024 * 1024

URL_PATTERN = re.compile(r"https?://[^\s]+", re.IGNORECASE)
PROCESS_LOCK = asyncio.Lock()


def get_url_filename(url):
    name = Path(unquote(urlparse(url).path)).name
    return name if name else "downloaded_file.bin"


async def download_url(url, output):
    parsed = urlparse(url)

    if parsed.scheme not in ("http", "https"):
        raise ValueError("فقط لینک HTTP یا HTTPS پشتیبانی می‌شود.")

    timeout = aiohttp.ClientTimeout(
        total=None,
        connect=60,
        sock_read=300
    )

    async with aiohttp.ClientSession(timeout=timeout) as session:
        async with session.get(url, allow_redirects=True) as response:
            response.raise_for_status()

            content_type = response.headers.get(
                "Content-Type", ""
            ).split(";")[0].lower()

            if content_type == "text/html" and output.suffix.lower() not in (".html", ".htm"):
                raise ValueError("این لینک صفحه وب است؛ لینک مستقیم فایل لازم است.")

            async with aiofiles.open(output, "wb") as file:
                async for chunk in response.content.iter_chunked(1024 * 1024):
                    await file.write(chunk)

    if not output.exists() or output.stat().st_size == 0:
        raise ValueError("فایل دانلود نشد یا خالی است.")

    return output


def make_zip(source):
    zip_path = source.with_name(source.name + ".zip")

    with zipfile.ZipFile(
        zip_path,
        "w",
        compression=zipfile.ZIP_DEFLATED,
        compresslevel=6
    ) as archive:
        archive.write(source, arcname=source.name)

    return zip_path


def split_zip(zip_path):
    parts = []

    with zip_path.open("rb") as source:
        index = 1

        while True:
            part_path = zip_path.with_name(
                f"{zip_path.name}.{index:03d}"
            )

            part_size = 0

            with part_path.open("wb") as destination:
                while part_size < PART_SIZE:
                    chunk = source.read(
                        min(BUFFER_SIZE, PART_SIZE - part_size)
                    )

                    if not chunk:
                        break

                    destination.write(chunk)
                    part_size += len(chunk)

            if part_size == 0:
                part_path.unlink(missing_ok=True)
                break

            parts.append(part_path)
            index += 1

    return parts


def format_size(size):
    return f"{size / (1024 * 1024):.1f} MiB"


async def send_zip_to_shad(app, zip_path, event):
    size = zip_path.stat().st_size

    if size <= PART_SIZE:
        await app.send_file(
            chat=SHAD_USER_GUID,
            file=str(zip_path),
            text=f"فایل فشرده‌شده: {zip_path.name}"
        )
        return 1

    parts = await asyncio.to_thread(split_zip, zip_path)
    total = len(parts)

    await event.reply(
        f"حجم ZIP برابر {format_size(size)} است؛ "
        f"در {total} بخش ارسال می‌شود."
    )

    for index, part in enumerate(parts, 1):
        await app.send_file(
            chat=SHAD_USER_GUID,
            file=str(part),
            text=f"{zip_path.name} | بخش {index}/{total}"
        )

        await event.reply(f"بخش {index} از {total} ارسال شد.")

    return total


app = Shad(SHAD_SESSION)


@app.on_new_message(~IsMe())
async def handle_message(event):
    message = (event.text or "").strip()

    if message == "فعال":
        await event.reply("فعال شد. لینک مستقیم فایل را ارسال کنید.")
        return

    match = URL_PATTERN.search(message)

    if not match:
        return

    url = match.group(0).rstrip(".,،؛;:!?؟)]}>")

    async with PROCESS_LOCK:
        job_dir = DOWNLOAD_DIR / uuid.uuid4().hex

        try:
            job_dir.mkdir(parents=True, exist_ok=True)

            await event.reply("لینک دریافت شد؛ دانلود شروع شد.")

            source = job_dir / get_url_filename(url)
            await download_url(url, source)

            await event.reply(
                f"دانلود انجام شد ({format_size(source.stat().st_size)}). "
                "در حال ساخت ZIP..."
            )

            zip_path = await asyncio.to_thread(make_zip, source)
            source.unlink(missing_ok=True)

            await event.reply("فشرده‌سازی تمام شد؛ ارسال به شاد شروع شد.")

            count = await send_zip_to_shad(app, zip_path, event)

            await event.reply(
                f"ارسال کامل شد. تعداد فایل‌های ارسال‌شده: {count}"
            )

        except Exception as error:
            print(f"Transfer error: {error}")

            try:
                await event.reply(f"خطا در انتقال فایل: {error}")
            except Exception:
                pass

        finally:
            shutil.rmtree(job_dir, ignore_errors=True)


def main():
    DOWNLOAD_DIR.mkdir(parents=True, exist_ok=True)

    try:
        app.run()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()