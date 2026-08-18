# HTML viewer in C
this is an implementation of an HTML viewer built with C using gtk and webkit2, it uses monitoring and polling for file watching meaning that you can view your html as you're typing into it and you will be able to see the effects which is awesome 

it doesn't view any html across the internet since i apparently didn't think to look into that but you can launch a local server on your machine and it can view the HTML served

it can only access the pages directory but if you wish to change that look into the static global variable `DEFAULT_HTML_FILE` and change it to whatever you wish it to be

clone:
```bash
git clone https://github.com/k-fwzy/HTML-view-in-C
```

install dependencies:
```bash
# debian/ubuntu
sudo apt-get install libgtk-3-dev libwebkit2gtk-4.0-dev

# fedora/RHEL
sudo dnf install gtk3-devel webkit2gtk4-devel
```

make commands:
```bash
# create directory for the binary
mkdir bin

# build the executable
make build

# run the executable
make run

# clean up
make clean
```