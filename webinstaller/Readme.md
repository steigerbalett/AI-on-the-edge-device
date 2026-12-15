# Webinstaller
This folder holds the files of the [Web Installer](https://steigerbalett.github.io/AI-on-the-edge-device/) (GitHub Pages).

It is deployed by the workflows:
- `release.yaml`: on every push to `main`, with the firmware of this build
- `manual-update-webinstaller.yaml`: manually (Actions -> Manual Web Installer Update), with the latest published release

GitHub Pages must use *GitHub Actions* as source (Settings -> Pages -> Build and deployment -> Source).
