# Strumenti

## Font e icone del display

`genera_font.py` disegna i caratteri a 1 bit e scrive in `src/fonts/` i file nel formato `GFXfont` di Adafruit GFX. **Per compilare il firmware non serve**: i file generati sono nel repository. Serve solo per cambiare corpo, peso o insieme dei caratteri.

Prima volta, dalla cartella del progetto (circa 5 MB di Pillow e 1,4 MB di font, esclusi da git):

```bash
python3 -m venv tools/.venv
tools/.venv/bin/pip install --only-binary :all: pillow==13.0.0
curl -fL --create-dirs -o tools/font-originali/Archivo-wdth-wght.ttf "https://raw.githubusercontent.com/google/fonts/56384eb502e39b51e8f286b4655f1414241b9e93/ofl/archivo/Archivo%5Bwdth%2Cwght%5D.ttf"
curl -fL --create-dirs -o tools/font-originali/SourceSans3-wght.ttf "https://raw.githubusercontent.com/google/fonts/914ec116571b1162d886aa402e715552221f0b77/ofl/sourcesans3/SourceSans3%5Bwght%5D.ttf"
curl -fL --create-dirs -o tools/font-originali/weathericons-regular-webfont.ttf "https://raw.githubusercontent.com/erikflowers/weather-icons/f7f6810f3e6a91b7b4d0e4efe4bdbffe282c78c1/font/weathericons-regular-webfont.ttf"
```

Poi, ogni volta:

```bash
tools/.venv/bin/python tools/genera_font.py
```

Il programma controlla lo SHA-256 dei font originali e si ferma se non sono quelli attesi. Le lettere si disegnano con l'hinting di FreeType; l'avanzamento è invece quello naturale del font, arrotondato all'intero.

I font generati sono versioni modificate sotto SIL OFL 1.1, con nomi neutri perché "Source" è un nome riservato. Le licenze sono in `licenses/`.
