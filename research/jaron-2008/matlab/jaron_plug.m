function out = jaron_plug(theta_deg, V)
%JARON_PLUG Closed-form circular-tube plug (R = 1, sigma = 1): paper Eqs. 1-4, 2006 paper Eqs. 13-16.
% out.vmin, out.emin, out.slope (-2 cos), out.pressure (2 cos), out.energy(V) for V given.
t = theta_deg(:) * pi/180; s = sin(t); c = cos(t);
out.vmin = 2*pi*(1-s)./c - (2*pi/3)*(2-3*s+s.^3)./c.^3;
out.afs = 4*pi./(1+s); out.aws = 4*pi*(1-s)./c;
out.emin = out.afs - out.aws.*c;
out.slope = -2*c; out.pressure = 2*c;
if nargin > 1, out.energy = out.emin + out.slope.*(V(:) - out.vmin); end
end
