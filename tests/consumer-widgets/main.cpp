#include <QApplication>

#include <v4l/camera/camera_grid_view.h>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);

    v4l::camera::CameraGridView view;
    view.setGrid(2, 2);
    if (view.channelCount() != 4) {
        return 1;
    }

    return 0;
}
