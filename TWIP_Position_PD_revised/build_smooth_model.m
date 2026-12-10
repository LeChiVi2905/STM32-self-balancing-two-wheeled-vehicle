function build_smooth_model
% Build and smoke-test the sampled Simulink model from the original SLX.
folder = fileparts(mfilename('fullpath'));
oldFolder = pwd;
restoreFolder = onCleanup(@() cd(oldFolder));
cd(folder);
oldFileGen = Simulink.fileGenControl('getConfig');
restoreFileGen = onCleanup(@() Simulink.fileGenControl('setConfig', 'config', oldFileGen));
cacheFolder = tempname;
Simulink.fileGenControl('set', 'CacheFolder', cacheFolder, ...
    'CodeGenFolder', cacheFolder, 'createDir', true);

firmware = fullfile(folder, '..', 'XE_CAN_BANG', 'Core');
config = fileread(fullfile(firmware, 'Inc', 'robot_config.h'));
bringup = fileread(fullfile(firmware, 'Src', 'bringup.c'));
robot = fileread(fullfile(firmware, 'Src', 'robot.c'));
dt = setting(bringup, 'SAMPLE_INTERVAL_MS') / 1000;
outer = setting(robot, 'POSITION_PERIOD_MS') / 1000;
voltageLimit = min(12, setting(config, 'ROBOT_BUS_V') * setting(config, 'ROBOT_MAX_DUTY'));
radius = setting(config, 'ROBOT_LEFT_RADIUS_M');

original = 'TWIN_FuzzyPD';
model = 'TWIN_FuzzyPD_smooth';
load_system(fullfile(folder, [original '.slx']));
save_system(original, fullfile(folder, [model '.slx']));
load_system(fullfile(folder, [model '.slx']));
set_param(model, 'SolverType', 'Fixed-step', 'Solver', 'ode4', 'FixedStep', '0.001', ...
    'StopTime', '15', 'ReturnWorkspaceOutputs', 'on', 'EnableMultiTasking', 'off');
set_param([model '/Saturation5'], 'UpperLimit', number(voltageLimit), ...
    'LowerLimit', number(-voltageLimit));

root = sfroot;
dynamics = root.find('-isa', 'Stateflow.EMChart', ...
    'Path', [model '/Subsystem/TWIP Dynamics']);
dynamics.Script = regexprep(dynamics.Script, '(?m)^R *= *[0-9.]+;', ['R = ' number(radius) ';']);

add_block('simulink/Discrete/Zero-Order Hold', [model '/Position loop 20 ms'], ...
    'SampleTime', number(outer));
insertBlock(model, 'vi tri/1', 'Gain2/1', 'Position loop 20 ms');
add_block('simulink/Discrete/Zero-Order Hold', [model '/Pitch sample 5 ms'], ...
    'SampleTime', number(dt));
insertBlock(model, 'Subsystem/2', 'Subtract1/1', 'Pitch sample 5 ms');

addFilter(model, 'Pitch reference filter', dt, setting(config, 'ROBOT_PITCH_REFERENCE_TAU_S'));
insertBlock(model, 'Saturation6/1', 'Subtract1/2', 'Pitch reference filter');
delete_line(model, 'Saturation6/1', 'To Workspace/1');
add_line(model, 'Pitch reference filter/1', 'To Workspace/1', 'autorouting', 'on');
delete_line(model, 'Saturation6/1', 'Scope/1');
add_line(model, 'Pitch reference filter/1', 'Scope/1', 'autorouting', 'on');

addFilter(model, 'Gyro rate filter', dt, setting(config, 'ROBOT_ANGLE_RATE_TAU_S'));
insertBlock(model, 'Subsystem/1', 'Gain/1', 'Gyro rate filter');
addFilter(model, 'Motor voltage filter', dt, setting(config, 'ROBOT_DUTY_TAU_S'));
insertBlock(model, 'Saturation5/1', 'Subsystem/1', 'Motor voltage filter');
delete_line(model, 'Saturation5/1', 'To Workspace2/1');
add_line(model, 'Motor voltage filter/1', 'To Workspace2/1', 'autorouting', 'on');
delete_line(model, 'Saturation5/1', 'Scope2/1');
add_line(model, 'Motor voltage filter/1', 'Scope2/1', 'autorouting', 'on');

add_block('simulink/User-Defined Functions/MATLAB Function', ...
    [model '/Position command ramp']);
commandRamp = root.find('-isa', 'Stateflow.EMChart', ...
    'Path', [model '/Position command ramp']);
commandRamp.ChartUpdate = 'DISCRETE';
commandRamp.SampleTime = number(outer);
speed = number(setting(config, 'ROBOT_REFERENCE_SPEED_MPS'));
accel = number(setting(config, 'ROBOT_REFERENCE_ACCEL_MPS2'));
commandRamp.Script = sprintf([ ...
    'function output = reference_ramp(target)\n' ...
    'persistent reference velocity\n' ...
    'if isempty(reference)\n' ...
    '    reference = 0; velocity = 0;\n' ...
    'end\n' ...
    'dt = %s; maxSpeed = %s; maxAccel = %s;\n' ...
    'remaining = target - reference;\n' ...
    'wanted = sign(remaining) * min(maxSpeed, sqrt(2 * maxAccel * abs(remaining)));\n' ...
    'velocity = velocity + max(-maxAccel * dt, min(maxAccel * dt, wanted - velocity));\n' ...
    'step = velocity * dt;\n' ...
    'if (remaining >= 0 && step >= remaining) || (remaining <= 0 && step <= remaining)\n' ...
    '    reference = target; velocity = 0;\n' ...
    'else\n' ...
    '    reference = reference + step;\n' ...
    'end\n' ...
    'output = reference;\n'], number(outer), speed, accel);
insertBlock(model, 'x_ref/1', 'Subtract/1', 'Position command ramp');
add_block('simulink/Sinks/To Workspace', [model '/Position log'], ...
    'VariableName', 'position', 'SaveFormat', 'Timeseries');
add_line(model, 'Subsystem/3', 'Position log/1', 'autorouting', 'on');

set_param([model '/Subsystem/Integrator3'], 'InitialCondition', '4*pi/180');
Simulink.BlockDiagram.arrangeSystem(model);
save_system(model);

tilt = sim(model);
move = Simulink.SimulationInput(model);
move = move.setBlockParameter([model '/Subsystem/Integrator3'], 'InitialCondition', '0');
move = move.setBlockParameter([model '/x_ref'], 'Value', '0.2');
moveResult = sim(move);
assert(abs(tilt.theta.Data(end)) < deg2rad(0.5), 'Tilt did not recover');
assert(abs(moveResult.position.Data(end) - 0.2) < 0.005, 'Move did not settle');
assert(max(abs(tilt.Va.Data)) <= voltageLimit + 1e-6, 'Voltage limit exceeded');
fprintf('Simulink OK: tilt final %.4f deg, move final %.2f mm\n', ...
    rad2deg(tilt.theta.Data(end)), 1000 * moveResult.position.Data(end));
close_system(model, 0);
end

function addFilter(model, name, sampleTime, tau)
alpha = sampleTime / (sampleTime + tau);
add_block('simulink/Discrete/Discrete Transfer Fcn', [model '/' name], ...
    'Numerator', ['[' number(alpha) ' 0]'], ...
    'Denominator', ['[1 ' number(alpha - 1) ']'], ...
    'SampleTime', number(sampleTime));
end

function insertBlock(model, source, target, block)
delete_line(model, source, target);
add_line(model, source, [block '/1'], 'autorouting', 'on');
add_line(model, [block '/1'], target, 'autorouting', 'on');
end

function value = setting(source, name)
token = regexp(source, ['(?m)^#define\s+' name '\s+([0-9.]+)'], 'tokens', 'once');
assert(~isempty(token), 'Missing firmware setting %s', name);
value = str2double(token{1});
end

function text = number(value)
text = sprintf('%.16g', value);
end
