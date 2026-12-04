function mustBeValidSocketName(x)
    % Argument validation function for target socket names used by SSH commands.
    if (~ischar(x) || (~isvector(x) && ~isempty(x)))
        error('SocketValidator:invalidSocketName', 'Target socket name must be a character vector.');
    end
    if (isempty(x))
        return;
    end
    if (isempty(regexp(x, '^[A-Za-z0-9_./:+,@-]+$', 'once')))
        error('SocketValidator:invalidSocketName', 'Target socket names may contain only letters, numbers, underscore, dot, slash, colon, comma, plus, at, and hyphen.');
    end
end
