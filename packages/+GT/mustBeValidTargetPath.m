function mustBeValidTargetPath(x)
    % Argument validation function for target paths used by SSH and SCP commands.
    if (~ischar(x) || (~isvector(x) && ~isempty(x)))
        error('PathValidator:invalidTargetPath', 'Target path must be a character vector.');
    end
    if (isempty(x) || (x(end) ~= '/') || isempty(regexp(x, '^[A-Za-z0-9_./~+-]+$', 'once')))
        error('PathValidator:invalidTargetPath', 'Target path must end with "/" and may contain only letters, numbers, underscore, dot, slash, tilde, plus, and hyphen.');
    end
end
