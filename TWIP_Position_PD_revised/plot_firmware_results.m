function plot_firmware_results
% Plot the reproducible A/B data written by simulate_firmware.py.
folder = fullfile(fileparts(mfilename('fullpath')), 'results');
data = readtable(fullfile(folder, 'traces.csv'), 'TextType', 'string', ...
    'VariableNamingRule', 'preserve');
plotFigure = figure('Visible', 'off', 'Color', 'white', 'Position', [100 100 1130 720]);
cleanup = onCleanup(@() close(plotFigure));
ink = [0.13 0.16 0.20];
set(plotFigure, 'DefaultAxesColor', 'white', 'DefaultAxesXColor', ink, ...
    'DefaultAxesYColor', ink, 'DefaultAxesGridColor', [0.50 0.54 0.60], ...
    'DefaultTextColor', ink);
tiledlayout(2, 2, 'TileSpacing', 'compact', 'Padding', 'compact');

nexttile;
plotCase(data, "tilt_4deg", "pitch_rad", 180/pi, [0 0.6]);
yline(0.5, ':'); yline(-0.5, ':');
title('Recovery from +4°', 'Color', ink); ylabel('Pitch (deg)');
legend('Original', 'Smoothed', 'Location', 'northeast', 'TextColor', ink, 'Color', 'white');

nexttile;
plotCase(data, "hold_with_noise", "duty", 100, [2 2.7]);
title('Hold with simulated sensor noise', 'Color', ink); ylabel('Duty (%)');

nexttile;
plotCase(data, "move_200mm", "position_m", 1000, [0 15]);
yline(200, ':');
title('200 mm move', 'Color', ink); ylabel('Position (mm)');

nexttile;
plotCase(data, "move_200mm", "duty", 100, [1 5]);
title('Motor command during the move', 'Color', ink); ylabel('Duty (%)');

sgtitle('TWIP firmware control before and after filtering', 'Color', ink);
exportgraphics(plotFigure, fullfile(folder, 'comparison.png'), 'Resolution', 155);
end

function plotCase(data, scenario, field, scale, limits)
hold on;
colors = [0.60 0.35 0.21; 0.10 0.40 0.60];
versions = ["original", "smoothed"];
for index = 1:numel(versions)
    rows = data.("case") == scenario & data.controller == versions(index);
    plot(data.time_s(rows), scale * data.(field)(rows), ...
        'Color', colors(index,:), 'LineWidth', 1.2);
end
xlim(limits); grid on;
xlabel('Time (s)');
end
