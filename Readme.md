# Pix4Life - CLI Image Manipulation Program

A versatile tool that enables users to perform various image editing operations through text-based commands. The program supports basic tasks like resizing, cropping, and rotating images, as well as more advanced functions such as applying filters (blur, sharpen, edge detection), adjusting brightness, and converting images to vibrant, colorful ASCII art.

## Features

1. Geometric Transformations
    - Description
      - Users can modify the spatial layout of images including resizing, cropping, and rotation.
    - Acceptance criteria
      - User can resize an image by specific pixel dimensions or percentage.
      - User can rotate an image by 90, 180, or 270 degrees.
      - User can crop an image to a specific region of interest (x, y, width, height). 

2. Advanced Kernel Filters & Color Adjustment
    - Description
      - Apply mathematical convolution matrices to effect image style and adjust basic color properties. 
    - Acceptance criteria
      - Support for standard kernels: Gaussian Blur, Sharpen, and Sobel Edge Detection.
      - Ability to adjust brightness and contrast via numerical thresholds.
      - Support for converting RGB images to Grayscale or Sepia. 

3. Smart Batch Processing & Command Chaining
    - Description
      - Allows a user to apply a sequential chain of operations to multiple images in a directory, significantly boosting productivity. 
    - Acceptance criteria
      - Accept a wildcard or directory path as input for processing multiple images.
      - Successfully apply and process operations (like resize, blur, brightness) in the exact order they appear on the command line.
      - Append a prefix/suffix to output filenames to prevent overwriting originals. If no custom prefix/suffix is provided by the user, the program must use a default suffix (e.g. <code>'edited'</code>). If a file with the generated name already exists (e.g., during subsequent runs), the program must append an increasing index (<code>_edited_1</code>, <code>_edited_2</code>, etc.) to guarantee non-destructive output.
      - Handle memory management efficiently to process multiple images sequentially without leaks.

4. Colorful ASCII Art Generation (Optional)
    - Description
      - A high-performance converter that translates pixel density into ASCII characters.
    - Acceptance criteria
      - Convert images to equivalent ASCII Art (Monochrome or Colorful).
      - For Colorful ASCII, If 24-bit TrueColor is supported, use full RGB ANSI codes; otherwise, fall back to 256-color (8-bit) ANSI codes.
      - For **single-file** processing, the <code>--view</code> flag can be used to explicitly print the ASCII output directly to the terminal for immediate viewing. If used alongside the dedicated output flag, the program must both print the output to the terminal and save it to the specified file.
      - Both Monochrome and Colorful ASCII output can be saved to <code>.txt</code> files. Monochrome files are universally viewable; Colorful files must be processed by a compatible terminal to display colors.


## Dependencies

- **GCC** (GNU Compiler Collection)
- **Make** (Build automation tool)
- **stb_image**: A header-only library used for loading and writing various image formats (PNG, JPG).
  - This library must be installed using the provided <code>third_party_installation.sh</code> script before compilation. 

## Coding Standards and Documentation

-  **Code Style**: The project adheres strictly to the K&R (Kernighan & Ritchie) code style.
-  **Documentation**: All source and header files are required to be well-documented using **Doxygen docstrings** for comprehensive API documentation.
-  **Source Structure**: All source (<code>.c</code>) and header (.h) files are located within the <code>./src</code> directory.
-  **Memory Safety**: The final program MUST NOT produce any memory leaks.

## Build Instructions

The project uses a standard <code>Makefile</code> that automatically resolves dependencies and only rebuilds changed files.

1. Clone the repository:
```bash
git clone 
cd pix4life
```

2. Install third-party libraries:
```bash
./third_party_installation.sh
```

3. Build the project:
```bash
make
```

4. Run tests:
```bash
make test
```

4b. Run memory leak checks (Valgrind):
```bash
make memcheck
```

5. Clean build artifacts:
```bash
make clean
```

6. Install the binary to <code>/usr/local/bin</code>:

```bash
sudo make install
```

## Usage Examples

Resize and Rotate an image:
```bash
./pix4life input.jpg --resize 800x600 --rotate 90 -o output.jpg
```

Apply Filters (Blur and Grayscale):
```bash
./pix4life photo.png --blur 5 --grayscale -o edited.png
```

Generate Monochrome ASCII Art for immediate viewing:
```bash
./pix4life avatar.jpg --ascii --view
```

Generate Colorful ASCII Art and save and view simultaneously:
```bash
./pix4life avatar.jpg --ascii --color --view -o avatar_color.txt
```

Batch process an entire folder and save to a new directory:
```bash
./pix4life ./photos/ --brightness 20 --contrast 10 -o ./processed_images/
```

Multiple inputs
```bash
./pix4life img1.png img2.png img3.png --grayscale
```

## CLI Notes

- When passing multiple input files (e.g. `./pix4life *.png --resize 50%`), put inputs before options.
- Multiple operations are applied in the order specifiex
- For colorful ASCII output files, the saved `.txt` contains ANSI escape codes and should be viewed in a compatible terminal.
- Batch processing is non-recursive
