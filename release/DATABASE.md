# Optional community patch database

The Generic projection mode needs no database. Community patches are optional and are not included in this ZIP because the project has not established permission to redistribute the imported patch collection.

For a personal database, run these commands from a POPSWide source checkout and use a source collection you are entitled to process. The dedicated input folder prevents unrelated local archives or RetroArch files from being imported. The importer preserves source attribution and the index builder emits `patches.pwix`:

```powershell
New-Item -ItemType Directory -Force personal-sources | Out-Null
git clone --filter=blob:none https://github.com/duckstation/chtdb.git personal-sources/.upstream-chtdb
python tools/ecosystem.py --root personal-sources --retroarch personal-sources\no-local-retroarch --output personal-sources\generated\ecosystem
python tools/build_indexed_db.py --catalog personal-sources\generated\ecosystem\catalog.json --verified personal-sources\no-validation.json --output personal-sources\patches.pwix
```

Those commands assume a POPSWide source checkout, Python 3, Git and DuckStation's `.cht` files. The DuckStation repository's processing scripts are MIT-licensed, but its patch entries retain their original authors' rights; check the source terms before sharing a generated database. Do not use extra archives unless their terms permit it. Copy the resulting file beside the PRX as `seplugins/popswide/patches.pwix`. A database that has no matching eligible patch still falls back to Generic.
