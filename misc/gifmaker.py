import os
import subprocess
import tempfile
import shutil

def png_to_gif(input_folder, output_gif, fps=10, width=900, height=700):
    """
    Convert a sequence of PNG files in a folder to a GIF.

    Args:
        input_folder (str): Path to the folder containing PNG files.
        output_gif (str): Path to save the output GIF.
        fps (int): Frames per second for the GIF.
        width (int): Target width to scale all images to.
        height (int): Target height to scale all images to.
    """
    # Get all PNG files in the folder and sort them
    png_files = [f for f in os.listdir(input_folder) if f.lower().endswith('.png')]
    png_files.sort()

    if not png_files:
        print(f"No PNG files found in {input_folder}")
        return

    # Create a temporary directory for numbered frames
    temp_dir = tempfile.mkdtemp()

    try:
        # Rename all PNGs to sequential frame numbers
        for i, png in enumerate(png_files):
            src = os.path.join(input_folder, png)
            dst = os.path.join(temp_dir, f"frame_{i:04d}.png")
            shutil.copy2(src, dst)

        # Use ffmpeg pattern matching to create GIF directly
        pattern = os.path.join(temp_dir, "frame_%04d.png")
        cmd = [
            'ffmpeg',
            '-framerate', str(fps),
            '-i', pattern,
            '-vf', f'scale={width}:{height}:force_original_aspect_ratio=decrease,pad={width}:{height}:(ow-iw)/2:(oh-ih)/2:color=black,setsar=1/1',
            '-y',
            output_gif
        ]
        result = subprocess.run(cmd, capture_output=True, text=True)
        
        if result.returncode != 0:
            print(f"Error: {result.stderr}")
        else:
            print(f"GIF created: {output_gif}")

    finally:
        # Clean up
        shutil.rmtree(temp_dir, ignore_errors=True)

if __name__ == "__main__":
    # Use absolute paths
    script_dir = os.path.dirname(os.path.abspath(__file__))
    input_folder = os.path.join(script_dir, 'src')
    output_gif = os.path.join(script_dir, 'output.gif')
    png_to_gif(input_folder, output_gif, fps=10)
